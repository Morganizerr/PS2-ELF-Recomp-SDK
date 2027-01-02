#pragma once

#include "ps2sdk/dma/dma_controller.hpp"
#include "ps2sdk/gif/gif_packet.hpp"
#include "ps2sdk/gs/gs_state.hpp"
#include "ps2sdk/types.hpp"
#include "ps2sdk/vif/vif_packet.hpp"
#include "ps2sdk/vu1/vu1_runtime.hpp"

#include <cstring>
#include <functional>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace ps2sdk::gs {

struct GraphicsBridgeStats {
    u64 dma_vif1_qwords = 0;
    u64 dma_gif_qwords = 0;
    u64 vif1_commands = 0;
    u64 vif1_direct_words = 0;
    u64 vu1_mpg_uploads = 0;
    u64 vu1_mscal_runs = 0;
    u64 path1_xgkick_packets = 0;
    u64 path2_direct_packets = 0;
    u64 path3_gif_packets = 0;
    u64 gif_tags_decoded = 0;
    u64 gif_reg_writes = 0;
    u64 gif_image_qwords = 0;
    u64 vram_bytes_uploaded = 0;
    u64 textured_sprites = 0;
    u64 alpha_blended_sprites = 0;
    u64 clut_sprites = 0;
    u64 frames_presented = 0;
    u64 last_present_checksum = 0;
};

/**
 * End-to-end PS2 graphics pipeline bridge:
 *   EE RAM -> DMAC (CH1 VIF1 / CH2 GIF) -> VIF1 (MPG/MSCAL/DIRECT) -> VU1 (XGKICK PATH1)
 *          -> GIF (PACKED / REGLIST / IMAGE) -> GS (RGBA32 framebuffer + Z/alpha/scissor)
 *          -> Vulkan staging frame present callback.
 */
class GraphicsBridge {
public:
    using Read32Callback = std::function<u32(GuestAddress addr)>;
    using Read64Callback = std::function<u64(GuestAddress addr)>;
    using PresentCallback = std::function<void(std::span<const u32> rgba, u32 width, u32 height)>;

    GraphicsBridge() = default;

    void Init(u32 width, u32 height, Read32Callback read32, Read64Callback read64) {
        read32_ = std::move(read32);
        read64_ = std::move(read64);
        dmac_.Reset();
        dmac_.SetRead64Callback(read64_);
        gs_.ConfigureFramebuffer(width, height);
        vram_staging_.clear();
        vram_staging_.reserve(16384);
        vu1_.Reset();
        vif1_ = vif::VifState{};
        stats_ = GraphicsBridgeStats{};

        // PATH1: VU1 XGKICK -> GIF -> GS
        vu1_.SetXgkickCallback([this](std::span<const u8> gif_bytes) {
            ++stats_.path1_xgkick_packets;
            SubmitGifBytes(gif_bytes);
        });

        // PATH2: DMAC CH1 (VIF1) -> VIF1 decoder -> VU1 MPG/MSCAL & DIRECT -> GIF -> GS
        dmac_.SetCallback(dma::DmaChannelId::Vif1, [this](dma::DmaChannelId, GuestAddress madr, u32 qwc) {
            stats_.dma_vif1_qwords += qwc;
            if (!read32_ || qwc == 0) return;
            const std::size_t word_count = static_cast<std::size_t>(qwc) * 4u;
            std::vector<u32> words(word_count);
            for (std::size_t i = 0; i < word_count; ++i) {
                words[i] = read32_(madr + static_cast<GuestAddress>(i * 4u));
            }
            const auto prev_cmds = vif1_.commands_processed;
            vif::VifPacketDecoder::DecodeWords(
                words,
                vif1_,
                [this](u32 byte_offset, std::span<const u32> code_words) {
                    ++stats_.vu1_mpg_uploads;
                    vu1_.UploadMicrocode(byte_offset, code_words);
                },
                [this](u32 start_byte_offset) {
                    ++stats_.vu1_mscal_runs;
                    vu1_.SetItops(vif1_.itop);
                    vu1_.LatchVif1Registers();
                    if (start_byte_offset != 0xFFFFFFFFu) {
                        vu1_.ExecuteMscal(start_byte_offset);
                    }
                },
                [this](std::span<const u32> gif_words) {
                    ++stats_.path2_direct_packets;
                    stats_.vif1_direct_words += gif_words.size();
                    SubmitGifWordsU32(gif_words);
                });
            stats_.vif1_commands += (vif1_.commands_processed - prev_cmds);
        });

        // PATH3: DMAC CH2 (GIF) -> GIF -> GS
        dmac_.SetCallback(dma::DmaChannelId::Gif, [this](dma::DmaChannelId, GuestAddress madr, u32 qwc) {
            stats_.dma_gif_qwords += qwc;
            if (!read64_ || qwc == 0) return;
            ++stats_.path3_gif_packets;
            const std::size_t u64_count = static_cast<std::size_t>(qwc) * 2u;
            std::vector<u64> qwords(u64_count);
            for (std::size_t i = 0; i < u64_count; ++i) {
                qwords[i] = read64_(madr + static_cast<GuestAddress>(i * 8u));
            }
            SubmitGifQwordsU64(qwords);
        });
    }

    void SetPresentCallback(PresentCallback cb) { present_cb_ = std::move(cb); }

    bool SubmitDmaVif1Normal(GuestAddress madr, u32 qwc) {
        return dmac_.TriggerNormalTransfer(dma::DmaChannelId::Vif1, madr, qwc);
    }

    bool SubmitDmaVif1Chain(GuestAddress tadr, std::size_t max_tags = 1024) {
        return dmac_.TriggerChainTransfer(dma::DmaChannelId::Vif1, tadr, read64_, max_tags);
    }

    bool SubmitDmaGifNormal(GuestAddress madr, u32 qwc) {
        return dmac_.TriggerNormalTransfer(dma::DmaChannelId::Gif, madr, qwc);
    }

    bool SubmitDmaGifChain(GuestAddress tadr, std::size_t max_tags = 1024) {
        return dmac_.TriggerChainTransfer(dma::DmaChannelId::Gif, tadr, read64_, max_tags);
    }

    bool WriteDmacMmio32(GuestAddress address, u32 value) {
        return dmac_.WriteMmio32(address, value);
    }

    [[nodiscard]] bool ReadDmacMmio32(GuestAddress address, u32& value) const noexcept {
        return dmac_.ReadMmio32(address, value);
    }

    void SetDmacInterruptCallback(dma::DmaController::InterruptCallback callback) {
        dmac_.SetInterruptCallback(std::move(callback));
    }

    gif::GifDecodeStats SubmitGifQwordsU64(std::span<const u64> qwords_u64) {
        const auto s = gif::GifPacketDecoder::DecodeStream(
            qwords_u64,
            [this](u8 reg, u64 value) {
                gs_.WriteReg(reg, value);
            },
            [this](u64 lo, u64 hi) {
                constexpr std::size_t kMaxStagingBytes = 1024u * 1024u;
                if (vram_staging_.size() + 16u <= kMaxStagingBytes) {
                    const std::size_t off = vram_staging_.size();
                    vram_staging_.resize(off + 16u);
                    std::memcpy(vram_staging_.data() + off, &lo, 8);
                    std::memcpy(vram_staging_.data() + off + 8, &hi, 8);
                }
                stats_.vram_bytes_uploaded += 16u;
            });
        stats_.gif_tags_decoded += s.tags_decoded;
        stats_.gif_reg_writes += s.reg_writes_emitted;
        stats_.gif_image_qwords += s.image_qwords;
        return s;
    }

    gif::GifDecodeStats SubmitGifWordsU32(std::span<const u32> words_u32) {
        const std::size_t n_u64 = words_u32.size() / 2u;
        std::vector<u64> qwords(n_u64);
        for (std::size_t i = 0; i < n_u64; ++i) {
            const u64 lo = words_u32[i * 2u];
            const u64 hi = words_u32[i * 2u + 1u];
            qwords[i] = lo | (hi << 32);
        }
        return SubmitGifQwordsU64(qwords);
    }

    gif::GifDecodeStats SubmitGifBytes(std::span<const u8> bytes) {
        const std::size_t n_u64 = bytes.size() / 8u;
        std::vector<u64> qwords(n_u64);
        if (n_u64 > 0) {
            std::memcpy(qwords.data(), bytes.data(), n_u64 * sizeof(u64));
        }
        return SubmitGifQwordsU64(qwords);
    }

    [[nodiscard]] u32 SampleVramRgba32(u32 tex_w, u32 tex_h, u32 tx, u32 ty, std::size_t base_byte_offset = 0) const noexcept {
        if (tex_w == 0 || tex_h == 0) return 0xFF000000u;
        const u32 cx = tx % tex_w;
        const u32 cy = ty % tex_h;
        const std::size_t off = base_byte_offset + (static_cast<std::size_t>(cy) * tex_w + cx) * 4u;
        if (off + 4u > vram_staging_.size()) return 0xFF000000u;
        u32 rgba = 0;
        std::memcpy(&rgba, vram_staging_.data() + off, 4u);
        return rgba;
    }

    void DrawTexturedSpriteFromVram(
        i32 x0, i32 y0, i32 x1, i32 y1,
        u32 tex_w, u32 tex_h,
        std::size_t base_byte_offset = 0,
        u32 z = 400) noexcept {
        if (tex_w == 0 || tex_h == 0 || x1 < x0 || y1 < y0) return;
        const i32 w = x1 - x0 + 1;
        const i32 h = y1 - y0 + 1;
        for (i32 py = y0; py <= y1; ++py) {
            const u32 ty = static_cast<u32>(((py - y0) * static_cast<i32>(tex_h)) / h);
            for (i32 px = x0; px <= x1; ++px) {
                const u32 tx = static_cast<u32>(((px - x0) * static_cast<i32>(tex_w)) / w);
                const u32 rgba = SampleVramRgba32(tex_w, tex_h, tx, ty, base_byte_offset);
                gs_.PlotPixel(px, py, rgba, z);
            }
        }
        ++gs_.draw_calls;
        ++stats_.textured_sprites;
    }

    void PlotPixelAlpha(i32 x, i32 y, u32 src_rgba, u32 z = 0) noexcept {
        if (x < 0 || y < 0 || x >= static_cast<i32>(gs_.fb_width) || y >= static_cast<i32>(gs_.fb_height)) return;
        const std::size_t idx = static_cast<std::size_t>(y) * gs_.fb_width + static_cast<std::size_t>(x);
        if (idx >= gs_.framebuffer.size() || idx >= gs_.zbuffer.size()) return;
        if (z < gs_.zbuffer[idx]) return;
        const u32 a = (src_rgba >> 24) & 0xFFu;
        if (a == 0u) return;
        const u32 dst = gs_.framebuffer[idx];
        const u32 inv = 255u - a;
        const u32 r = (((src_rgba >> 0) & 0xFFu) * a + ((dst >> 0) & 0xFFu) * inv) / 255u;
        const u32 g = (((src_rgba >> 8) & 0xFFu) * a + ((dst >> 8) & 0xFFu) * inv) / 255u;
        const u32 b = (((src_rgba >> 16) & 0xFFu) * a + ((dst >> 16) & 0xFFu) * inv) / 255u;
        gs_.framebuffer[idx] = (0xFFu << 24) | (b << 16) | (g << 8) | r;
        gs_.zbuffer[idx] = z;
        ++gs_.pixels_written;
    }

    void DrawAlphaSprite(i32 x0, i32 y0, i32 x1, i32 y1, u32 src_rgba, u32 z = 500) noexcept {
        if (x1 < x0 || y1 < y0) return;
        for (i32 py = y0; py <= y1; ++py) {
            for (i32 px = x0; px <= x1; ++px) {
                PlotPixelAlpha(px, py, src_rgba, z);
            }
        }
        ++gs_.draw_calls;
        ++stats_.alpha_blended_sprites;
    }

    [[nodiscard]] u32 SampleVramClut4(
        u32 tex_w, u32 tex_h, u32 tx, u32 ty,
        std::size_t index_byte_offset, std::size_t clut_byte_offset) const noexcept {
        if (tex_w == 0 || tex_h == 0) return 0xFF000000u;
        const u32 cx = tx % tex_w;
        const u32 cy = ty % tex_h;
        const std::size_t pix = static_cast<std::size_t>(cy) * tex_w + cx;
        const std::size_t idx_off = index_byte_offset + (pix >> 1);
        if (idx_off >= vram_staging_.size()) return 0xFF000000u;
        const u8 packed = vram_staging_[idx_off];
        const u32 pal_idx = (pix & 1u) ? ((packed >> 4) & 0x0Fu) : (packed & 0x0Fu);
        const std::size_t col_off = clut_byte_offset + pal_idx * 4u;
        if (col_off + 4u > vram_staging_.size()) return 0xFF000000u;
        u32 rgba = 0;
        std::memcpy(&rgba, vram_staging_.data() + col_off, 4u);
        return rgba;
    }

    void DrawClut4SpriteFromVram(
        i32 x0, i32 y0, i32 x1, i32 y1,
        u32 tex_w, u32 tex_h,
        std::size_t index_byte_offset, std::size_t clut_byte_offset,
        u32 z = 420) noexcept {
        if (tex_w == 0 || tex_h == 0 || x1 < x0 || y1 < y0) return;
        const i32 w = x1 - x0 + 1;
        const i32 h = y1 - y0 + 1;
        for (i32 py = y0; py <= y1; ++py) {
            const u32 ty = static_cast<u32>(((py - y0) * static_cast<i32>(tex_h)) / h);
            for (i32 px = x0; px <= x1; ++px) {
                const u32 tx = static_cast<u32>(((px - x0) * static_cast<i32>(tex_w)) / w);
                const u32 rgba = SampleVramClut4(tex_w, tex_h, tx, ty, index_byte_offset, clut_byte_offset);
                PlotPixelAlpha(px, py, rgba, z);
            }
        }
        ++gs_.draw_calls;
        ++stats_.clut_sprites;
    }

    void PresentFrame() {
        u64 hash = 14695981039346656037ull;
        const std::size_t step = gs_.framebuffer.size() > 2048 ? (gs_.framebuffer.size() / 2048) : 1;
        for (std::size_t i = 0; i < gs_.framebuffer.size(); i += step) {
            hash ^= static_cast<u64>(gs_.framebuffer[i]);
            hash *= 1099511628211ull;
        }
        stats_.last_present_checksum = hash;
        ++stats_.frames_presented;
        if (present_cb_) {
            present_cb_(gs_.framebuffer, gs_.fb_width, gs_.fb_height);
        }
    }

    [[nodiscard]] std::span<const u32> FramebufferRgba() const noexcept { return gs_.framebuffer; }
    [[nodiscard]] std::span<const u8> VramStaging() const noexcept { return vram_staging_; }
    [[nodiscard]] const GsState& Gs() const noexcept { return gs_; }
    [[nodiscard]] GsState& Gs() noexcept { return gs_; }
    [[nodiscard]] vu1::Vu1Runtime& Vu1() noexcept { return vu1_; }
    [[nodiscard]] const vif::VifState& Vif1State() const noexcept { return vif1_; }
    [[nodiscard]] const GraphicsBridgeStats& Stats() const noexcept { return stats_; }

    [[nodiscard]] std::string FormatTelemetryReport() const {
        std::ostringstream oss;
        oss << "=== DMAC / VIF1 / GIF -> Vulkan Bridge (v0.8.4) ===\n"
            << "Framebuffer:          " << gs_.fb_width << "x" << gs_.fb_height << " (RGBA32)\n"
            << "DMA CH1 (VIF1) QWC:   " << stats_.dma_vif1_qwords << "\n"
            << "DMA CH2 (GIF) QWC:    " << stats_.dma_gif_qwords << "\n"
            << "VIF1 Commands:        " << stats_.vif1_commands << "\n"
            << "VIF1 DIRECT Words:    " << stats_.vif1_direct_words << "\n"
            << "VU1 MPG / MSCAL:      " << stats_.vu1_mpg_uploads << " / " << stats_.vu1_mscal_runs << "\n"
            << "GIF Paths (P1/P2/P3): " << stats_.path1_xgkick_packets << " / "
            << stats_.path2_direct_packets << " / " << stats_.path3_gif_packets << "\n"
            << "GIF Tags / RegWrites: " << stats_.gif_tags_decoded << " / " << stats_.gif_reg_writes << "\n"
            << "GIF IMAGE QWC / VRAM: " << stats_.gif_image_qwords << " (" << stats_.vram_bytes_uploaded << " B)\n"
            << "GS Draw / TexSprites: " << gs_.draw_calls << " / " << stats_.textured_sprites << "\n"
            << "GS Alpha / CLUT4:     " << stats_.alpha_blended_sprites << " / " << stats_.clut_sprites << "\n"
            << "GS Pixels Written:    " << gs_.pixels_written << "\n"
            << "Frames Presented:     " << stats_.frames_presented << "\n";
        return oss.str();
    }

private:
    Read32Callback read32_;
    Read64Callback read64_;
    PresentCallback present_cb_;
    dma::DmaController dmac_{};
    vif::VifState vif1_{};
    vu1::Vu1Runtime vu1_{};
    GsState gs_{};
    GraphicsBridgeStats stats_{};
    std::vector<u8> vram_staging_{};
};

}  // namespace ps2sdk::gs
