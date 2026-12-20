// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project particle motion, deterministic and bounded.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace luvarek_dust {
enum class Style { dust, pixel, gravity, vortex };
inline Style style(std::string_view s) {
    if(s=="pixel")return Style::pixel;
    if(s=="gravity")return Style::gravity;
    if(s=="vortex")return Style::vortex;
    return Style::dust;
}
inline float unit(std::uint32_t x){
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return float(x & 0xffffu)/65535.f;
}
struct Particle { float x,y,w,h,dx,dy,scale,angle,alpha; };
// Tile dimensions partition the whole source; a hard cap bounds per-frame work.
template<class Emit> void particles(int w,int h,int count,int size,int speed,Style mode,double progress,Emit emit){
    if(w<=0||h<=0||!std::isfinite(progress))return;
    const float t=float(std::clamp(progress,0.,1.));
    if(t>=1.f)return;
    count=std::clamp(count,128,2048);size=std::clamp(size,50,150);speed=std::clamp(speed,50,200);
    const int nx=std::clamp(int(std::sqrt(double(count)*w/h)),1,count);
    const int ny=std::max(1,count/nx);
    const float sw=float(w)/nx,sh=float(h)/ny;
    const float travel=std::clamp(std::hypot(float(w),float(h))*.22f,36.f,220.f)*speed/100.f;
    for(int j=0;j<ny;++j)for(int i=0;i<nx;++i){
        const auto id=std::uint32_t(j*nx+i+1);
        const float a=unit(id*3),b=unit(id*3+1),c=unit(id*3+2);
        const float delay=.22f*a;
        const float k=std::clamp((t-delay)/(1-delay),0.f,1.f);
        const float x=i*sw,y=j*sh,rx=(i+.5f)/nx-.5f,ry=(j+.5f)/ny-.5f;
        float dx=0,dy=0,angle=0,shrink=0;
        switch(mode){
        case Style::dust: dx=(rx*.9f+b-.5f)*travel*k;dy=(-.3f-.7f*c)*travel*k+travel*.22f*k*k;angle=(b-.5f)*2*k;shrink=.75f;break;
        case Style::pixel: dx=(rx+.3f*(b-.5f))*travel*k;dy=(ry+.3f*(c-.5f))*travel*k;shrink=.45f;break;
        case Style::gravity: dx=(b-.5f)*travel*.35f*k;dy=travel*(.18f*k+1.2f*k*k);angle=(c-.5f)*3*k;shrink=.2f;break;
        case Style::vortex: {const float theta=2.8f*k;const float cs=std::cos(theta),sn=std::sin(theta);dx=(rx*w*(cs*(1-.8f*k)-1)-ry*h*sn*(1-.8f*k))*speed/100.f;dy=(rx*w*sn*(1-.8f*k)+ry*h*(cs*(1-.8f*k)-1))*speed/100.f;angle=theta;shrink=.65f;break;}
        }
        const float scale=std::max(.05f,1.f+k*(size/100.f-1.f)-shrink*k);
        const float alpha=(1-k)*(1-k);
        emit(Particle{x,y,sw,sh,dx,dy,scale,angle,alpha});
    }
}
}
