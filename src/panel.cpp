#include "panel.hpp"
#include "notes.hpp"
#include <algorithm>
#include <cmath>

namespace sl {

// Embedded 32x32 assets (placeholder - actual would be loaded from resources)
namespace asset {
    inline uint32_t panel[1024] = {};      // 32x32
    inline uint32_t border[1024] = {};
    inline uint32_t frame[1024] = {};
    inline uint32_t pin[256] = {};         // 16x16
    // Initialize with default patterns at runtime
}

inline Color over(Color a, Color b) {
    float alpha = a.a + b.a * (1 - a.a);
    if (alpha <= 0) return {};
    return {(a.r * a.a + b.r * b.a * (1 - a.a)) / alpha,
            (a.g * a.a + b.g * b.a * (1 - a.a)) / alpha,
            (a.b * a.a + b.b * b.a * (1 - a.a)) / alpha,
            alpha};
}

inline Color tint(uint32_t px, Color tint) {
    auto a = rgba(px);
    return {a.r * tint.r, a.g * tint.g, a.b * tint.b, a.a * tint.a};
}

std::vector<Quad> panelMesh(Note const& n, Panel p) {
    std::vector<Quad> q;
    if (!n.texture || n.opacity <= 0 || p.halfWidth <= 0 || p.halfHeight <= 0) return q;
    
    auto fill = rgba(n.fillColor);
    auto border = rgba(n.borderColor);
    auto shade = fill;
    shade.r *= 0.72f; shade.g *= 0.72f; shade.b *= 0.72f;
    
    if (n.texture == 1) {
        auto pixel = [&](int x, int y) {
            auto c = over(tint(asset::border[y * 32 + x], border), tint(asset::panel[y * 32 + x], fill));
            c.a *= n.opacity;
            return c;
        };
        raster<32>(q, pixel,
            [&](int k) { return sliceCoord(k, p.halfWidth, n.scale * 0.5); },
            [&](int k) { return -sliceCoord(k, p.halfHeight, n.scale * 0.5); });
        return q;
    }
    
    if (n.texture == 2) {
        auto pixel = [&](int x, int y) {
            auto c = over(tint(asset::border[y * 32 + x], border), tint(asset::frame[y * 32 + x], fill));
            c.a *= n.opacity;
            return c;
        };
        raster<32>(q, pixel,
            [&](int k) { return sliceCoord(k, p.halfWidth, n.scale * 0.5); },
            [&](int k) { return -sliceCoord(k, p.halfHeight, n.scale * 0.5); });
        return q;
    }
    
    if (n.texture >= 5) {
        auto pixel = [&](int x, int y) {
            int d = std::min({x, y, 31 - x, 31 - y});
            bool outline = false, visible = true;
            switch (n.texture) {
                case 5: outline = d == 0; break;
                case 6: outline = d == 0 || d == 3; break;
                case 7: outline = d < 2 && ((x < 7 || x > 24) && (y < 7 || y > 24)); break;
                case 8: {
                    int a = std::max({0, 5 - x, x - 26});
                    int b = std::max({0, 5 - y, y - 26});
                    visible = a * a + b * b <= 25;
                    outline = d < 2 || (a * a + b * b >= 16 && a && b);
                    break;
                }
                case 9: outline = d < 2 && ((d == x || d == 31 - x) ? (y / 4) % 2 == 0 : (x / 4) % 2 == 0); break;
            }
            auto c = outline ? border : fill;
            c.a *= visible ? n.opacity : 0;
            return c;
        };
        raster<32>(q, pixel,
            [&](int k) { return sliceCoord(k, p.halfWidth, n.scale * 0.5); },
            [&](int k) { return -sliceCoord(k, p.halfHeight, n.scale * 0.5); });
        return q;
    }
    
    fill.a *= n.opacity;
    border.a *= n.opacity;
    shade.a *= n.opacity;
    
    auto add = [&](double l, double b, double r, double t, Color c) {
        if (r > l && t > b && c.a > 0) q.push_back({l, b, r, t, c});
    };
    
    double w = p.halfWidth, h = p.halfHeight, b = std::min({n.scale, w, h});
    add(-w, -h, w, -h + b, border);
    add(-w, h - b, w, h, border);
    add(-w, -h + b, -w + b, h - b, border);
    add(w - b, -h + b, w, h - b, border);
    
    int rows = std::clamp(int(std::ceil((2 * h - 2 * b) / (4 * n.scale))), 1, 32);
    int cols = n.texture == 4 ? std::clamp(int(std::ceil((2 * w - 2 * b) / (4 * n.scale))), 1, 64) : 1;
    
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < cols; i++)
            add(-w + b + (2 * w - 2 * b) * i / cols,
                -h + b + (2 * h - 2 * b) * j / rows,
                -w + b + (2 * w - 2 * b) * (i + 1) / cols,
                -h + b + (2 * h - 2 * b) * (j + 1) / rows,
                (i + j) % 2 ? shade : fill);
    return q;
}

void mirrorMesh(std::vector<Quad>& q) {
    for (auto& a : q) {
        auto x = a.x0;
        a.x0 = -a.x1;
        a.x1 = -x;
    }
}

std::vector<Quad> markers(Note const& n, Panel p, bool rear) {
    constexpr double size = 0.15, gap = 0.0375;
    std::vector<Quad> q;
    double top = p.halfHeight + gap + size;
    double center = (rear ? -1 : 1) * (p.halfWidth - size * 0.5);
    
    auto x16 = [&](int k) { return center - size * 0.5 + size * k / 16; };
    auto y16 = [&](int k) { return top - size * k / 16; };
    
    if (n.pinned) {
        raster<16>(q, [](int x, int y) {
            auto c = rgba(asset::pin[y * 16 + x]);
            if (c.a > 0) { c.r = 0.72f; c.g = 0.42f; c.b = 1.0f; }
            return c;
        }, x16, y16);
        center += (rear ? 1 : -1) * (size + gap);
    }
    
    if (n.starred) {
        constexpr std::array<std::string_view, 9> shape = {
            "....x....", "....x....", "...xxx...", "xxxxxxxxx",
            ".xxxxxxx.", "..xxxxx..", "..xx.xx..", ".xx...xx.", ".x.....x."
        };
        raster<9>(q, [&](int x, int y) {
            return shape[y][x] == 'x' ? rgba(0xFFFFD54F) : Color{};
        },
        [&](int k) { return center - size * 0.5 + size * k / 9; },
        [&](int k) { return top - size * k / 9; });
    }
    return q;
}

} // namespace sl