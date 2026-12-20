// SPDX-License-Identifier: GPL-3.0-or-later
#include "../compositor/elastic.hpp"
#include <iostream>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::cerr << "Failed at line " << __LINE__ << '\n'; return 1; } } while(false)
int main(){
    using namespace std::chrono_literals;
    // Normal Luvarek frame: override-redirect, but has the WM marker.
    CHECK(elasticSurfaceEligible(true,true,false,false,false));
    CHECK(!elasticSurfaceEligible(true,false,false,false,false)); // popup
    CHECK(elasticSurfaceEligible(false,false,false,false,false)); // other WM
    CHECK(!elasticSurfaceEligible(true,true,true,false,false)); // panel/desktop
    CHECK(!elasticSurfaceEligible(true,true,false,true,false)); // tiled/maximized/bare
    CHECK(!elasticSurfaceEligible(true,true,false,false,true)); // fullscreen
    ElasticSpring s; auto t=ElasticSpring::Clock::time_point{}+1s;
    CHECK(!s.active());
    s.moved(50,-30,400,300,100,t); auto p=s.offset();
    CHECK(p.x<0&&p.y>0&&s.active());
    s.advance(t+200ms,30); CHECK(s.offset().x>0); // damped rebound
    s.advance(t+1500ms,30); CHECK(!s.active());
    s.moved(100000,-100000,100,200,150,t+2s);p=s.offset();
    CHECK(std::abs(p.x)<=10&&std::abs(p.y)<=10);
    for(int i=1;i<100;++i){s.moved(i%2?80:-80,40,100,200,150,t+2s+i*8ms);p=s.offset();CHECK(std::abs(p.x)<=10&&std::abs(p.y)<=10);}
    s.reset();CHECK(!s.active()&&!s.offset().active());
    ElasticSpring low,high;low.moved(10,0,400,300,25,t);high.moved(10,0,400,300,150,t);CHECK(std::abs(high.offset().x)>std::abs(low.offset().x));
    // The analytic solution must not depend on frame rate when below the cap.
    ElasticSpring a,b;a.moved(10,0,400,300,100,t);b=a;
    a.advance(t+90ms,30);for(int i=1;i<=9;++i)b.advance(t+i*10ms,30);
    CHECK(std::abs(a.offset().x-b.offset().x)<.001);
    std::cout<<"Elastic spring tests passed\n";
}
