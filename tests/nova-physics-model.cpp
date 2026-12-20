// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/novaphysics.hpp"
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": " #x "\n";return 1;}}while(0)
int main(){
    for(int n:{1,4,12,24,48}){
        luvarek::dockvisual::NovaPhysics model(n,648,324,25);
        int frames=0;while(model.step())CHECK(++frames<360);
        CHECK(!model.step());CHECK(model.bodies.size()==std::size_t(n));
        for(const auto &b:model.bodies){CHECK(std::isfinite(b.x)&&std::isfinite(b.y));CHECK(b.x>=25&&b.x<=623&&b.y>=25&&b.y<=299);}
        for(std::size_t i=0;i<model.bodies.size();++i)for(std::size_t j=i+1;j<model.bodies.size();++j){const auto &a=model.bodies[i],&b=model.bodies[j];CHECK(std::hypot(a.x-b.x,a.y-b.y)>47);}
    }
    return 0;
}
