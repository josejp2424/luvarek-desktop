// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/dockfactorylayout.hpp"
#include <iostream>
#include <cstdlib>
using luvarek::dock::factorySlots;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL: "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){
    const auto exact=factorySlots(1600,{0,0,0,0});
    CHECK(exact[0].start==0 && exact[0].length==200);
    CHECK(exact[1].start==261 && exact[1].length==593);
    CHECK(exact[2].start==930 && exact[2].length==462);
    CHECK(exact[3].start==1444 && exact[3].length==156);
    for(int width:{720,768,1024,1366,1600,1920,2560}){
        for(auto minimum:{std::array<int,4>{80,150,0,100},std::array<int,4>{120,200,110,120}}){
            const auto slots=factorySlots(width,minimum);
            for(int i=0;i<4;++i){CHECK(slots[i].start>=0);CHECK(slots[i].length>=minimum[i]);CHECK(slots[i].start+slots[i].length<=width);if(i)CHECK(slots[i].start>=slots[i-1].start+slots[i-1].length);}
        }
    }
    const auto tiny=factorySlots(100,{100,200,300,400});
    for(int i=0;i<4;++i){CHECK(tiny[i].start+tiny[i].length<=100);if(i)CHECK(tiny[i].start>=tiny[i-1].start+tiny[i-1].length);}
    std::cout<<"PASS: reference geometry, scaled slots and non-overlap\n";
}
