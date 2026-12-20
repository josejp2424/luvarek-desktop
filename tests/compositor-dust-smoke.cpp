// SPDX-License-Identifier: GPL-3.0-or-later
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <string>
#include <algorithm>
using namespace std::chrono_literals;
int main(int argc,char** argv){
 const bool enabled=argc>1&&std::string(argv[1])!="--dust-off";
 Display* d=XOpenDisplay(nullptr);if(!d)return 1;Window root=DefaultRootWindow(d),overlay=XCompositeGetOverlayWindow(d,root);
 Atom square=XInternAtom(d,"_LUVAREK_SQUARE",False),close=XInternAtom(d,"_LUVAREK_CLOSE_EFFECT",False);
 constexpr int wx=220,wy=170,ww=200,wh=120;
 auto wait=[&](auto f,int ms){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);do{if(f())return true;std::this_thread::sleep_for(10ms);}while(std::chrono::steady_clock::now()<end);return false;};
 struct Sample{int total=0,outside=0;bool valid=false;};
 auto sample=[&](){Sample s;XImage* im=XGetImage(d,overlay,0,0,640,480,AllPlanes,ZPixmap);if(!im)return s;s.valid=true;for(int y=0;y<480;y+=3)for(int x=0;x<640;x+=3){auto p=XGetPixel(im,x,y);if((p>>16&255)>(p>>8&255)+30&&(p>>16&255)>(p&255)+30){++s.total;if(x<wx-2||x>=wx+ww+2||y<wy-2||y>=wy+wh+2)++s.outside;}}XDestroyImage(im);return s;};
 auto create=[&](){XSetWindowAttributes a{};a.override_redirect=True;a.background_pixel=0xef2020;auto w=XCreateWindow(d,root,wx,wy,ww,wh,0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);unsigned long v=0;XChangeProperty(d,w,square,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&v),1);XMapWindow(d,w);XSync(d,False);return w;};
 auto visible=[&](){auto s=sample();return s.valid&&s.total>1500&&s.outside==0;};
 auto empty=[&](){auto s=sample();return s.valid&&s.total==0;};
 bool ok=true;
 auto check=[&](bool pass,const char* stage){if(!pass){std::cerr<<"Dust: "<<stage<<" failed\n";ok=false;}};
 auto w=create();check(wait(visible,2500),"initial map");
 XUnmapWindow(d,w);XSync(d,False);check(wait(empty,250),"minimize without particles");
 // Verify that minimizing does not start a delayed particle animation either.
 auto quietUntil=std::chrono::steady_clock::now()+100ms;
 while(std::chrono::steady_clock::now()<quietUntil){if(!empty()){check(false,"minimize remains clear");break;}std::this_thread::sleep_for(10ms);}
 XDestroyWindow(d,w);w=create();check(wait(visible,2500),"second map");
 const auto baseline=sample();
 XEvent e{};e.xclient.type=ClientMessage;e.xclient.window=w;e.xclient.message_type=close;e.xclient.format=32;XSendEvent(d,root,False,SubstructureNotifyMask,&e);XDestroyWindow(d,w);XSync(d,False);
 if(enabled){
   // Pixel and Gravity preserve much more of the source area early on than Dust.
   // Look throughout the 1000ms animation for displaced red fragments, rather
   // than requiring every style to shrink below an arbitrary area by 480ms.
   // An ordinary fade, immediate disappearance or a stuck intact window cannot pass.
   int maxOutside=0,minInside=baseline.total;bool moved=wait([&]{auto s=sample();if(!s.valid)return false;maxOutside=std::max(maxOutside,s.outside);minInside=std::min(minInside,s.total-s.outside);return s.total>30&&s.outside>=8&&s.total-s.outside<baseline.total*9/10;},850);
   if(!moved)std::cerr<<"Dust: baseline="<<baseline.total<<" maxOutside="<<maxOutside<<" minInside="<<minInside<<'\n';
   check(moved,"visible displaced close particles");
 }else check(wait(empty,250),"disabled close");
 check(wait(empty,1800),"animation expiry");
 XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);return ok?0:2;
}
