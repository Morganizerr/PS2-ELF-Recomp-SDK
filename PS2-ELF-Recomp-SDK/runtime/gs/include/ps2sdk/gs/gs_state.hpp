#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ps2sdk::gs {

enum class GsReg : u8 {
    Prim = 0x00,
    Rgbaq = 0x01,
    St = 0x02,
    Uv = 0x03,
    Xyzf2 = 0x04,
    Xyz2 = 0x05,
    Tex0_1 = 0x06,
    Scissor_1 = 0x40,
    Alpha_1 = 0x42,
    Test_1 = 0x47,
    Frame_1 = 0x4C,
    Zbuf_1 = 0x4E,
    Bitbltbuf = 0x50,
    Trxpos = 0x51,
    Trxreg = 0x52,
    Trxdir = 0x53,
};

enum class GsPrimType : u8 {
    Point = 0,
    Line = 1,
    LineStrip = 2,
    Triangle = 3,
    TriangleStrip = 4,
    TriangleFan = 5,
    Sprite = 6,
};

struct GsVertex {
    i32 x = 0;
    i32 y = 0;
    u32 z = 0;
    u32 rgba = 0;
};

struct GsScissor {
    i32 x0 = 0;
    i32 y0 = 0;
    i32 x1 = 0;
    i32 y1 = 0;
};

struct GsState {
    std::array<u64, 128> regs{};
    u64 primitive_submissions = 0;
    u64 draw_calls = 0;
    u64 pixels_written = 0;
    u64 pixels_culled_scissor = 0;
    u64 pixels_culled_alpha = 0;
    u64 pixels_culled_depth = 0;
    u64 tex_uploads = 0;

    // RGBA32 framebuffer + 32-bit depth buffer
    u32 fb_width = 0;
    u32 fb_height = 0;
    std::vector<u32> framebuffer;
    std::vector<u32> zbuffer;
    std::vector<GsVertex> vertex_queue;
    GsScissor scissor{};

    void ConfigureFramebuffer(u32 width, u32 height) {
        fb_width = width;
        fb_height = height;
        const std::size_t pixels = static_cast<std::size_t>(width) * height;
        framebuffer.assign(pixels, 0xFF000000u);
        zbuffer.assign(pixels, 0u);
        scissor = GsScissor{0, 0, width > 0 ? static_cast<i32>(width) - 1 : 0,
                            height > 0 ? static_cast<i32>(height) - 1 : 0};
    }

    void ClearFramebuffer(u32 rgba, u32 z = 0) {
        std::fill(framebuffer.begin(), framebuffer.end(), rgba);
        std::fill(zbuffer.begin(), zbuffer.end(), z);
    }

    [[nodiscard]] u32 ReadPixel(u32 x, u32 y) const noexcept {
        if (x >= fb_width || y >= fb_height) return 0;
        return framebuffer[static_cast<std::size_t>(y) * fb_width + x];
    }

    [[nodiscard]] u32 ReadDepth(u32 x, u32 y) const noexcept {
        if (x >= fb_width || y >= fb_height) return 0;
        return zbuffer[static_cast<std::size_t>(y) * fb_width + x];
    }

    void PlotPixel(i32 x, i32 y, u32 rgba, u32 z = 0) noexcept {
        if (x < 0 || y < 0 || static_cast<u32>(x) >= fb_width || static_cast<u32>(y) >= fb_height) {
            return;
        }
        if (x < scissor.x0 || x > scissor.x1 || y < scissor.y0 || y > scissor.y1) {
            ++pixels_culled_scissor;
            return;
        }

        const u64 test = regs[static_cast<u8>(GsReg::Test_1)];
        const bool ate = (test & 1u) != 0;
        const u8 atst = static_cast<u8>((test >> 1) & 0x7u);
        const u8 aref = static_cast<u8>((test >> 4) & 0xFFu);
        const bool zte = ((test >> 16) & 1u) != 0;
        const u8 ztst = static_cast<u8>((test >> 17) & 0x3u);

        const u8 src_a = static_cast<u8>((rgba >> 24) & 0xFFu);
        if (ate && !PassAlphaTest(src_a, atst, aref)) {
            ++pixels_culled_alpha;
            return;
        }

        const std::size_t idx = static_cast<std::size_t>(y) * fb_width + static_cast<u32>(x);
        if (zte && !PassDepthTest(z, zbuffer[idx], ztst)) {
            ++pixels_culled_depth;
            return;
        }

        const u64 prim_reg = regs[static_cast<u8>(GsReg::Prim)];
        const bool abe = ((prim_reg >> 6) & 1u) != 0;
        if (abe) {
            framebuffer[idx] = BlendPixel(rgba, framebuffer[idx]);
        } else {
            framebuffer[idx] = rgba;
        }

        const u64 zbuf_reg = regs[static_cast<u8>(GsReg::Zbuf_1)];
        const bool zmsk = ((zbuf_reg >> 32) & 1u) != 0;
        if (!zmsk && zte) {
            zbuffer[idx] = z;
        }
        ++pixels_written;
    }

    void WriteReg(u8 addr, u64 value) noexcept {
        if (addr >= regs.size()) return;
        regs[addr] = value;

        if (addr == static_cast<u8>(GsReg::Scissor_1)) {
            scissor.x0 = static_cast<i32>(value & 0x7FFu);
            scissor.x1 = static_cast<i32>((value >> 16) & 0x7FFu);
            scissor.y0 = static_cast<i32>((value >> 32) & 0x7FFu);
            scissor.y1 = static_cast<i32>((value >> 48) & 0x7FFu);
        } else if (addr == static_cast<u8>(GsReg::Prim)) {
            vertex_queue.clear();
        } else if (addr == static_cast<u8>(GsReg::Trxdir)) {
            ++tex_uploads;
        } else if (addr == static_cast<u8>(GsReg::Xyz2) || addr == static_cast<u8>(GsReg::Xyzf2)) {
            ++primitive_submissions;
            PushVertexFromXyz2(value);
        }
    }

    [[nodiscard]] u64 ReadReg(u8 addr) const noexcept {
        return addr < regs.size() ? regs[addr] : 0;
    }

private:
    static bool PassAlphaTest(u8 a, u8 atst, u8 aref) noexcept {
        switch (atst) {
            case 0: return false;
            case 1: return true;
            case 2: return a < aref;
            case 3: return a <= aref;
            case 4: return a == aref;
            case 5: return a >= aref;
            case 6: return a > aref;
            case 7: return a != aref;
            default: return true;
        }
    }

    static bool PassDepthTest(u32 z, u32 dst_z, u8 ztst) noexcept {
        switch (ztst) {
            case 0: return false;
            case 1: return true;
            case 2: return z >= dst_z;
            case 3: return z > dst_z;
            default: return true;
        }
    }

    // Standard PS2 GS alpha blend (Cs - Cd) * (As / 128) + Cd (default ALPHA_1=0x44)
    static u32 BlendPixel(u32 src, u32 dst) noexcept {
        const u32 a = std::min<u32>((src >> 24) & 0xFFu, 128u);
        auto ch = [&](u32 shift) -> u32 {
            const i32 s = static_cast<i32>((src >> shift) & 0xFFu);
            const i32 d = static_cast<i32>((dst >> shift) & 0xFFu);
            const i32 out = d + (((s - d) * static_cast<i32>(a)) >> 7);
            return static_cast<u32>(std::clamp(out, 0, 255));
        };
        const u32 r = ch(0);
        const u32 g = ch(8);
        const u32 b = ch(16);
        const u32 da = (dst >> 24) & 0xFFu;
        return r | (g << 8) | (b << 16) | (da << 24);
    }

    void PushVertexFromXyz2(u64 xyz) noexcept {
        if (fb_width == 0 || fb_height == 0) return;
        const i32 x = static_cast<i32>((xyz & 0xFFFFu) >> 4);
        const i32 y = static_cast<i32>(((xyz >> 16) & 0xFFFFu) >> 4);
        const u32 z = static_cast<u32>((xyz >> 32) & 0xFFFFFFFFu);
        const u32 rgba = static_cast<u32>(regs[static_cast<u8>(GsReg::Rgbaq)] & 0xFFFFFFFFu);
        const auto prim = static_cast<GsPrimType>(regs[static_cast<u8>(GsReg::Prim)] & 0x7u);

        vertex_queue.push_back(GsVertex{x, y, z, rgba});

        if (prim == GsPrimType::Point) {
            PlotPixel(x, y, rgba, z);
            vertex_queue.clear();
            ++draw_calls;
        } else if (prim == GsPrimType::Line && vertex_queue.size() >= 2) {
            RasterizeLine(vertex_queue[0], vertex_queue[1]);
            vertex_queue.clear();
            ++draw_calls;
        } else if (prim == GsPrimType::LineStrip && vertex_queue.size() >= 2) {
            RasterizeLine(vertex_queue[vertex_queue.size() - 2], vertex_queue.back());
            ++draw_calls;
        } else if (prim == GsPrimType::Sprite && vertex_queue.size() >= 2) {
            const auto& v0 = vertex_queue[0];
            const auto& v1 = vertex_queue[1];
            const i32 x0 = std::min(v0.x, v1.x);
            const i32 x1 = std::max(v0.x, v1.x);
            const i32 y0 = std::min(v0.y, v1.y);
            const i32 y1 = std::max(v0.y, v1.y);
            for (i32 py = y0; py <= y1; ++py) {
                for (i32 px = x0; px <= x1; ++px) {
                    PlotPixel(px, py, v1.rgba, v1.z);
                }
            }
            vertex_queue.clear();
            ++draw_calls;
        } else if (prim == GsPrimType::Triangle && vertex_queue.size() >= 3) {
            RasterizeTriangle(vertex_queue[0], vertex_queue[1], vertex_queue[2]);
            vertex_queue.clear();
            ++draw_calls;
        } else if (prim == GsPrimType::TriangleStrip && vertex_queue.size() >= 3) {
            const std::size_t n = vertex_queue.size();
            RasterizeTriangle(vertex_queue[n - 3], vertex_queue[n - 2], vertex_queue[n - 1]);
            ++draw_calls;
        } else if (prim == GsPrimType::TriangleFan && vertex_queue.size() >= 3) {
            const std::size_t n = vertex_queue.size();
            RasterizeTriangle(vertex_queue[0], vertex_queue[n - 2], vertex_queue[n - 1]);
            ++draw_calls;
        }
    }

    void RasterizeLine(const GsVertex& v0, const GsVertex& v1) noexcept {
        i32 x0 = v0.x, y0 = v0.y;
        const i32 x1 = v1.x, y1 = v1.y;
        const i32 dx = std::abs(x1 - x0);
        const i32 dy = -std::abs(y1 - y0);
        const i32 sx = x0 < x1 ? 1 : -1;
        const i32 sy = y0 < y1 ? 1 : -1;
        i32 err = dx + dy;
        while (true) {
            PlotPixel(x0, y0, v1.rgba, v1.z);
            if (x0 == x1 && y0 == y1) break;
            const i32 e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    void RasterizeTriangle(const GsVertex& v0, const GsVertex& v1, const GsVertex& v2) noexcept {
        const i32 min_x = std::max<i32>(0, std::min({v0.x, v1.x, v2.x}));
        const i32 max_x = std::min<i32>(static_cast<i32>(fb_width) - 1, std::max({v0.x, v1.x, v2.x}));
        const i32 min_y = std::max<i32>(0, std::min({v0.y, v1.y, v2.y}));
        const i32 max_y = std::min<i32>(static_cast<i32>(fb_height) - 1, std::max({v0.y, v1.y, v2.y}));

        auto edge = [](const GsVertex& a, const GsVertex& b, i32 px, i32 py) -> i64 {
            return static_cast<i64>(px - a.x) * (b.y - a.y) -
                   static_cast<i64>(py - a.y) * (b.x - a.x);
        };

        const i64 area = edge(v0, v1, v2.x, v2.y);
        if (area == 0) return;

        for (i32 y = min_y; y <= max_y; ++y) {
            for (i32 x = min_x; x <= max_x; ++x) {
                const i64 w0 = edge(v1, v2, x, y);
                const i64 w1 = edge(v2, v0, x, y);
                const i64 w2 = edge(v0, v1, x, y);
                const bool inside = area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                                             : (w0 <= 0 && w1 <= 0 && w2 <= 0);
                if (inside) {
                    PlotPixel(x, y, v2.rgba, v2.z);
                }
            }
        }
    }
};

}  // namespace ps2sdk::gs
