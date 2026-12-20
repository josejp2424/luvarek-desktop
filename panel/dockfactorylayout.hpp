// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace luvarek::dock {
// The Essora reference layout (1600 logical pixels). Hidden modules keep their slot.
struct FactorySlot { int start=0, length=0; };
inline std::array<FactorySlot,4> factorySlots(int available, const std::array<int,4>& minimum)
{
    constexpr std::array<int,4> starts{0,261,930,1444}, lengths{200,593,462,156};
    available=std::max(1,available);
    std::array<FactorySlot,4> result{};
    std::array<int,4> sizes{};
    int total=0;
    for(int i=0;i<4;++i){sizes[i]=std::max(minimum[i],int(std::lround(lengths[i]*available/1600.0)));total+=sizes[i];}
    const int gap=std::min(8,std::max(0,(available-4)/3));
    // Reduce preferred spare room before reducing any actual content minimum.
    for(int i=2;i>=0 && total+3*gap>available;--i){const int cut=std::min(std::max(0,sizes[i]-minimum[i]),total+3*gap-available);sizes[i]-=cut;total-=cut;}
    if(total+3*gap>available){const int cut=std::min(std::max(0,sizes[3]-minimum[3]),total+3*gap-available);sizes[3]-=cut;total-=cut;}
    const int actualGap=std::max(0,std::min(gap,(available-total)/3));
    // Extremely small screens: distribute available space instead of creating overlaps.
    if(total>available){int left=available;for(int i=0;i<4;++i){sizes[i]=i==3?left:std::min(left,int(std::lround(double(sizes[i])*available/total)));left-=sizes[i];}}
    int cursor=0;
    for(int i=0;i<4;++i){int remaining=0;for(int j=i+1;j<4;++j)remaining+=sizes[j]+actualGap;
        int preferred=int(std::lround(starts[i]*available/1600.0));
        result[i]={std::clamp(preferred,cursor,std::max(cursor,available-sizes[i]-remaining)),sizes[i]};cursor=result[i].start+sizes[i]+actualGap;}
    return result;
}
}
