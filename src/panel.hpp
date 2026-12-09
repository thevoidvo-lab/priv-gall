#pragma once
#include "notes.hpp"
#include <vector>
#include <array>

namespace sl {

struct Quad {
    double x0, y0, x1, y1;
    Color color;
};

// Nine-slice panel rendering
inline double sliceCoord(int k, double half, double scale) {
    double edge = std::min(8.0 * scale, half * 0.8);
    if (k <= 8) return -half + edge * k / 8;
    if (k >= 24) return half - edge + edge * (k - 24) / 8;
    return -half + edge + (2 * half - 2 * edge) * (k - 8) / 16;
}

template <int N, class Pixel, class X, class Y>
void raster(std::vector<Quad>& out, Pixel pixel, X x, Y y) {
    std::array<bool, N * N> used{};
    for (int j = 0; j < N; j++) {
        for (int i = 0; i < N; i++) {
            auto ix = j * N + i;
            if (used[ix]) continue;
            auto c = pixel(i, j);
            if (c.a <= 0) { used[ix] = true; continue; }
            int w = 1, h = 1;
            while (i + w < N && !used[ix + w] && pixel(i + w, j) == c) ++w;
            for (; j + h < N; h++) {
                bool ok = true;
                for (int k = 0; k < w; k++)
                    if (used[(j + h) * N + i + k] || !(pixel(i + k, j + h) == c)) { ok = false; break; }
                if (!ok) break;
            }
            for (int dy = 0; dy < h; dy++)
                for (int dx = 0; dx < w; dx++)
                    used[(j + dy) * N + i + dx] = true;
            out.push_back({x(i), y(j + h), x(i + w), y(j), c});
        }
    }
}

std::vector<Quad> panelMesh(Note const& n, Panel p);
std::vector<Quad> markers(Note const& n, Panel p, bool rear = false);
void mirrorMesh(std::vector<Quad>& q);

} // namespace sl