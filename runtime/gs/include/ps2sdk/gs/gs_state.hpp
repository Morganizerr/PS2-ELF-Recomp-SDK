#pragma once

#include "ps2sdk/types.hpp"

#include <algorithm>
#include <array>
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
    Alpha_1 = 0x42,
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

struct GsState {
    std::array<u64, 128> regs{};
    u64 primitive_submissions = 0;
    u64 draw_calls = 0;
    u64 pixels_written = 0;
    u64 tex_uploads = 0;

    // Minimal RGBA32 framebuffer representation for homebrew rendering & verification
    u32 fb_width = 0;
    u32 fb_height = 0;
    std::vector<u32> framebuffer;
    std::vector<GsVertex> vertex_queue;

    void ConfigureFramebuffer(u32 width, u32 height) {
        fb_width = width;
        fb_height = height;
        framebuffer.assign(static_cast<std::size_t>(width) * height, 0xFF000000u);
    }

    void ClearFramebuffer(u32 rgba) {
        std::fill(framebuffer.begin(), framebuffer.end(), rgba);
    }

    [[nodiscard]] u32 ReadPixel(u32 x, u32 y) const noexcept {
        if (x >= fb_width || y >= fb_height) return 0;
        return framebuffer[static_cast<std::size_t>(y) * fb_width + x];
    }

    void PlotPixel(i32 x, i32 y, u32 rgba) noexcept {
        if (x < 0 || y < 0 || static_cast<u32>(x) >= fb_width || static_cast<u32>(y) >= fb_height) {
            return;
        }
        framebuffer[static_cast<std::size_t>(y) * fb_width + static_cast<u32>(x)] = rgba;
        ++pixels_written;
    }

    void WriteReg(u8 addr, u64 value) noexcept {
        if (addr >= regs.size()) return;
        regs[addr] = value;

        if (addr == static_cast<u8>(GsReg::Trxdir)) {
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
    void PushVertexFromXyz2(u64 xyz) noexcept {
        if (fb_width == 0 || fb_height == 0) return;
        // Fixed-point 12.4 coordinates in X/Y per PS2 GS spec
        const i32 x = static_cast<i32>((xyz & 0xFFFFu) >> 4);
        const i32 y = static_cast<i32>(((xyz >> 16) & 0xFFFFu) >> 4);
        const u32 z = static_cast<u32>((xyz >> 32) & 0xFFFFFFFFu);
        const u32 rgba = static_cast<u32>(regs[static_cast<u8>(GsReg::Rgbaq)] & 0xFFFFFFFFu);
        const auto prim = static_cast<GsPrimType>(regs[static_cast<u8>(GsReg::Prim)] & 0x7u);

        vertex_queue.push_back(GsVertex{x, y, z, rgba});

        if (prim == GsPrimType::Point) {
            PlotPixel(x, y, rgba);
            vertex_queue.clear();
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
                    PlotPixel(px, py, v1.rgba);
                }
            }
            vertex_queue.clear();
            ++draw_calls;
        } else if (prim == GsPrimType::Triangle && vertex_queue.size() >= 3) {
            RasterizeTriangle(vertex_queue[0], vertex_queue[1], vertex_queue[2]);
            vertex_queue.clear();
            ++draw_calls;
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
                    PlotPixel(x, y, v2.rgba);
                }
            }
        }
    }
};

}  // namespace ps2sdk::gs
