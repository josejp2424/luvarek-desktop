// SPDX-License-Identifier: GPL-3.0-or-later
#include "../compositor/dust.hpp"
#include <iostream>
#include <vector>
using namespace luvarek_dust;
#define CHECK(x) do{if(!(x)){std::cerr<<"Dust model failure at "<<__LINE__<<'\n';return 1;}}while(0)
int main(){
 for(auto mode:{Style::dust,Style::pixel,Style::gravity,Style::vortex})for(auto dims:{std::pair{1920,1080},std::pair{1,4096},std::pair{4096,1},std::pair{20,20}}){
  int n=0;double area=0;bool good=true;particles(dims.first,dims.second,768,100,100,mode,0,[&](const Particle& p){++n;area+=double(p.w)*p.h;good&=p.dx==0&&p.dy==0&&p.angle==0&&p.scale==1&&p.alpha==1;});
  CHECK(n>0&&n<=768&&good&&std::abs(area-double(dims.first)*dims.second)<double(dims.first)*dims.second*.0001);
  int prev=n;n=0;bool motion=false;particles(dims.first,dims.second,768,150,200,mode,.5,[&](const Particle& p){++n;good&=std::isfinite(p.dx)&&std::isfinite(p.dy)&&std::isfinite(p.angle)&&p.scale>0&&p.alpha>=0&&p.alpha<1;motion|=std::abs(p.dx)+std::abs(p.dy)>1;});CHECK(n==prev&&good&&motion);
  n=0;particles(dims.first,dims.second,768,100,100,mode,1,[&](const Particle&){++n;});CHECK(n==0);
 }
 int n=0;particles(800,600,100000,100,100,Style::dust,.25,[&](const Particle&){++n;});CHECK(n<=2048&&n>0);
 CHECK(style("vortex")==Style::vortex&&style("invalid")==Style::dust);
 std::cout<<"Dust: four styles, bounded tile count, coverage, motion and expiry passed\n";
}
