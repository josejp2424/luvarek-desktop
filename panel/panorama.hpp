// SPDX-License-Identifier: GPL-3.0-or-later
// Original Luvarek Panorama layout. No toolkit or compositor dependency.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace luvarek::panorama {
struct Rect { int x, y, w, h; };
// Choose a centred grid whose individual cells are as large as possible at the
// desired aspect ratio. Leave the last incomplete row centred as well.
inline std::vector<Rect> grid(int count, Rect area, int gap, double aspect)
{
    if (count <= 0 || area.w <= 0 || area.h <= 0 || !std::isfinite(aspect) || aspect <= 0)
        return {};
    gap = std::max(0, gap);
    int bestCols = 0, bestW = 0, bestH = 0, bestGap = gap;
    long long best = 0;
    for (int cols = 1; cols <= count; ++cols) {
        const int rows = (count - 1) / cols + 1;
        if (cols > area.w || rows > area.h) continue;
        int g = gap;
        if (cols > 1) g = std::min(g, (area.w - cols) / (cols - 1));
        if (rows > 1) g = std::min(g, (area.h - rows) / (rows - 1));
        const int aw = (area.w - (cols - 1) * g) / cols;
        const int ah = (area.h - (rows - 1) * g) / rows;
        const int w = std::max(1, int(std::min(double(aw), ah * aspect)));
        const int h = std::max(1, int(std::min(double(ah), w / aspect)));
        const long long score = 1LL * w * h;
        if (score > best) { best = score; bestCols = cols; bestW = w; bestH = h; bestGap = g; }
    }
    if (!bestCols) return {};
    const int rows = (count - 1) / bestCols + 1;
    int y = area.y + (area.h - rows * bestH - (rows - 1) * bestGap) / 2;
    std::vector<Rect> out;
    for (int row = 0; row < rows; ++row) {
        const int n = std::min(bestCols, count - row * bestCols);
        int x = area.x + (area.w - n * bestW - (n - 1) * bestGap) / 2;
        for (int col = 0; col < n; ++col) {
            out.push_back({x, y, bestW, bestH});
            x += bestW + bestGap;
        }
        y += bestH + bestGap;
    }
    return out;
}
inline int workspace(int desktop, bool sticky, int current, int count)
{
    return std::clamp(sticky ? current : desktop, 0, std::max(0, count - 1));
}
} // namespace luvarek::panorama
