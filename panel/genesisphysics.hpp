// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace luvarek::genesis {
// The dock finishes its fall before the independently animated buttons enter.
// Stagger is bounded even with dozens of applications or multiple module windows.
struct Pose { bool visible; double offset, rotation; };
inline Pose pose(double time, bool icon, int index, int count, double distance,
                 double screenHeight, int gravity, int bounce, bool rotate)
{
    const double rank = double(index) / std::max(1, count - 1);
    const double start = icon ? .40 + .13 * rank : .045 * rank;
    const double end = icon ? 1.0 : .40;
    if (time < start) return {false, 0, 0};
    const double u = std::clamp((time - start) / (end - start), 0.0, 1.0);
    if (u >= 1) return {true, 0, 0};
    const double landing = .48 + .18 * (1 - std::clamp(gravity, 10, 100) / 100.0);
    double y;
    if (u < landing) y = -distance * (1 - std::pow(u / landing, 2));
    else {
        const double v = (u - landing) / (1 - landing);
        y = -std::abs(std::sin(v * 12)) * screenHeight * (icon ? .13 : .035)
            * (std::clamp(bounce, 0, 100) / 100.0) * std::pow(1 - v, 2);
    }
    return {true, y, icon && rotate ? std::sin(u * 10 + index) * 35 * (1 - u) : 0};
}
}
