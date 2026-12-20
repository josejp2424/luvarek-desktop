// SPDX-License-Identifier: GPL-3.0-or-later
#include "../wm/flow.hpp"
#include <iostream>
#include <cstdlib>
using namespace luvarek::flow;
static void check(bool ok,const char *msg) { if(!ok){std::cerr<<msg<<'\n';std::exit(1);} }
static bool near(double a,double b) { return std::abs(a-b)<1e-8; }
int main(){
    check(near(offset(0,3,4),1)&&near(offset(3,0,4),-1),"wrap");
    check(near(offset(1,0,2),1)&&near(offset(0,1,2),-1),"two windows");
    check(near(offset(5,0,1),0),"one window");
    check(near(ease(0),0)&&near(ease(1),1)&&near(ease(.5),.5),"ease endpoints");
    const auto center=project(0,500,200,400,240);
    check(near(center[0].x,300)&&near(center[0].y,80)&&near(center[2].x,700)&&near(center[2].y,320),"central card");
    for(int i=-250;i<=250;++i){
        double d=i/100.;auto q=project(d,500,200,400,240),mirror=project(-d,500,200,400,240);
        for(size_t j=0;j<4;++j)check(std::isfinite(q[j].x)&&std::isfinite(q[j].y),"finite projection");
        check(q[0].x<q[1].x&&q[0].y<q[3].y&&q[1].y<q[2].y,"nondegenerate quad");
        check(near(q[0].x+mirror[1].x,1000)&&near(q[0].y,mirror[1].y),"mirror symmetry");
    }
    check(!near(project(1,500,200,400,240)[0].y,project(1,500,200,400,240)[1].y),"perspective tilt");
    for(int n=2;n<100;++n)for(int i=0;i<n;++i){double d=offset((i+1)%n,i,n);check(near(std::abs(d),1),"cyclic step");}
    std::cout<<"Flow geometry OK\n";
}
