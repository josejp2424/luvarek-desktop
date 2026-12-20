// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace luvarek::dockvisual {
// Coordinates in logical pixels. Bounded, deterministic simulation, no dependencies.
struct NovaBody { double x=0,y=0,vx=0,vy=0,angle=0; };
class NovaPhysics {
public:
    NovaPhysics(int count, double width, double height, double radius)
        : w(width), h(height), r(radius) {
        for(int i=0;i<count;++i) {
            const double fraction=std::fmod(.38+i*.61803398875,1.0);
            bodies.push_back({r+fraction*std::max(0.,w-2*r), -r-i*r*1.25,
                              (fraction-.5)*130,0,0});
        }
    }
    bool step() {
        if(done)return false;
        constexpr double dt=1./120.;
        for(int sub=0;sub<2;++sub) {
            for(auto &b:bodies) {
                b.vy+=900*dt;b.vx*=.998;b.x+=b.vx*dt;b.y+=b.vy*dt;
                b.angle+=b.vx*dt/r*57.2957795;
            }
            for(int pass=0;pass<5;++pass) {
                for(std::size_t i=0;i<bodies.size();++i)for(std::size_t j=i+1;j<bodies.size();++j) {
                    auto &a=bodies[i];auto &b=bodies[j];double dx=b.x-a.x,dy=b.y-a.y;
                    double dist=std::hypot(dx,dy);if(dist>=2*r)continue;
                    if(dist<1e-6){dx=1e-6;dy=0;dist=1e-6;}
                    const double nx=dx/dist,ny=dy/dist,over=(2*r-dist)*.5;
                    a.x-=nx*over;a.y-=ny*over;b.x+=nx*over;b.y+=ny*over;
                    const double speed=(b.vx-a.vx)*nx+(b.vy-a.vy)*ny;
                    if(speed<0){const double impulse=-speed*.62;a.vx-=nx*impulse;a.vy-=ny*impulse;b.vx+=nx*impulse;b.vy+=ny*impulse;}
                }
                for(auto &b:bodies){
                    if(b.x<r){b.x=r;b.vx=std::abs(b.vx)*.42;}
                    if(b.x>w-r){b.x=w-r;b.vx=-std::abs(b.vx)*.42;}
                    if(b.y>h-r){b.y=h-r;if(b.vy>0)b.vy=b.vy>35?-b.vy*.32:0;b.vx*=.83;}
                }
            }
        }
        bool still=true;
        for(auto &b:bodies)if(b.y<r||std::hypot(b.vx,b.vy)>18)still=false;
        quiet=still?quiet+1:0;
        // Stop updating when settled; hard cap also protects against a jam.
        if(++frames>=360||quiet>=24){
            // A packed tray can jam. Keep every category reachable rather than
            // leaving an icon above the visible canvas when the timer stops.
            bool valid=true;
            for(const auto &b:bodies)if(b.y<r||b.y>h-r||b.x<r||b.x>w-r)valid=false;
            for(std::size_t i=0;i<bodies.size();++i)for(std::size_t j=i+1;j<bodies.size();++j)
                if(std::hypot(bodies[i].x-bodies[j].x,bodies[i].y-bodies[j].y)<1.85*r)valid=false;
            if(!valid){
                const int cols=std::max(1,int(w/(2*r)));
                const double pitch=w/cols;
                for(std::size_t i=0;i<bodies.size();++i){auto &b=bodies[i];b.x=(i%cols+.5)*pitch;b.y=h-r-(i/cols)*2*r;b.angle=0;b.vx=b.vy=0;}
            }
            done=true;return false;
        }
        return true;
    }
    std::vector<NovaBody> bodies;
private:
    double w,h,r;int frames=0,quiet=0;bool done=false;
};
}
