// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Flow: original projective card layout, independent of Qt and X11.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace luvarek::flow
{
struct Point { double x, y; };
using Quad = std::array<Point, 4>;

// Signed cyclic offset, with a deterministic tie for two windows.
inline double offset(double index, double center, int count)
{
    if (count < 2) return 0.;
    double d = std::fmod(index - center, double(count));
    if (d > count / 2.) d -= count;
    if (d < -count / 2.) d += count;
    return d;
}
inline double ease(double t)
{
    t = std::clamp(t, 0., 1.);
    return t*t*(3.-2.*t);
}
inline Quad project(double d, double cx, double cy, double w, double h)
{
    // Rotate the card about its vertical axis, then perspective-project it.
    const double a = std::abs(d), sign = d < 0. ? -1. : 1.;
    const double yaw = -sign * .88 * std::min(a, 1.);
    const double scale = 1. / (1. + .24*a);
    const double shift = sign * w * (.76*std::min(a,1.) + .34*std::max(a-1.,0.));
    const double distance = 2.7*w;
    Quad q{};
    constexpr std::array<Point,4> corners{{{-.5,-.5},{.5,-.5},{.5,.5},{-.5,.5}}};
    for (size_t i=0;i<q.size();++i) {
        const double x = corners[i].x*w*scale, y = corners[i].y*h*scale;
        const double z = -x*std::sin(yaw);
        const double k = distance/(distance-z);
        q[i] = {cx+shift+x*std::cos(yaw)*k, cy+y*k};
    }
    return q;
}
} // namespace luvarek::flow
