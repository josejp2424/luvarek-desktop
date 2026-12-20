// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/effectpolicy.hpp"
#include "../compositor/motion_fx.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
int main(){using namespace luvarek::effects;
    for(unsigned mask=0;mask<32;++mask){auto n=normalize(mask);assert(normalize(n)==n);assert(!(n&Orbit)||!(n&(Panorama|Direct)));assert(!(n&Dust)||!(n&MotionClose));if(mask&Orbit)assert(n&Orbit);if(mask&Dust)assert(n&Dust);
        for(auto f:{Orbit,Panorama,Dust,MotionClose,Direct}){auto v=enable(n,f);assert(v&f);assert(!(v&conflicts(f)));assert(normalize(v)==v);assert((v&~(conflicts(f)|f))==(n&~(conflicts(f)|f)));}}
    using namespace luvarek_motion;
    for(auto key:{"fade","zoom","slide","fold","magic"}){assert(valid(key));auto st=style(key);assert(!pose(st,1).active());assert(pose(st,0).amount==1);assert(pose(st,.5).amount==.5);assert(pose(st,2).amount==0);assert(pose(st,-1).amount==1);assert(pose(st,.5).active()==(st!=Style::fade));}
    assert(!valid("unknown"));assert(style("unknown")==Style::fade);std::cout<<"32 legacy combinations, 160 activation cases and Motion FX parameters OK\n";
}
