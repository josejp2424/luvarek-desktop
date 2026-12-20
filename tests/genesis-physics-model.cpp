// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/genesisphysics.hpp"
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; return 1; } } while (0)
int main()
{
    using luvarek::genesis::pose;
    for (int count : {1, 4, 20, 100}) for (int i=0; i<count; ++i) {
        auto p = [&](double t, bool icon, int gravity=65, int bounce=45, bool rotate=true) {
            return pose(t, icon, i, count, 720, 768, gravity, bounce, rotate);
        };
        CHECK(!p(.399, true).visible);
        CHECK(p(.4, false).visible && p(.4, false).offset == 0);
        CHECK(p(.54, true).visible && p(.54, true).offset < 0);
        CHECK(p(1, true).offset == 0 && p(1, true).rotation == 0);
        for (int frame=0; frame<=1000; ++frame) {
            const double t=frame/1000.0;
            auto a=p(t,true), b=p(t,false);
            CHECK(std::isfinite(a.offset) && std::isfinite(a.rotation));
            CHECK(a.offset <= 0 && b.offset <= 0 && b.rotation == 0);
            CHECK(p(t,true,65,45,false).rotation == 0);
        }
    }
    const auto quiet=pose(.90,true,0,1,720,768,65,0,true);
    const auto rebound=pose(.90,true,0,1,720,768,65,100,true);
    CHECK(quiet.offset == 0 && rebound.offset < 0);
    CHECK(pose(.55,true,0,1,720,768,100,45,true).offset > pose(.55,true,0,1,720,768,10,45,true).offset);
    std::cout << "Genesis: distinct dock/icon phases, stagger, gravity, rebound and rotation OK\n";
}
