// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace luvarek::effects {
enum Flag : unsigned { Orbit=1, Panorama=2, Dust=4, MotionClose=8, Direct=16 };
// Only effects sharing an exclusive action or incompatible composition policy.
constexpr unsigned conflicts(unsigned f){switch(f){case Orbit:return Panorama|Direct;case Panorama:return Orbit;case Direct:return Orbit;case Dust:return MotionClose;case MotionClose:return Dust;default:return 0;}}
constexpr unsigned enable(unsigned current,Flag f){return (current&~conflicts(f))|f;}
// Old configurations retain Orbit, then Dust. Non-conflicting flags are untouched.
constexpr unsigned normalize(unsigned current){if(current&Orbit)current&=~(Panorama|Direct);if(current&Dust)current&=~MotionClose;return current;}
}
