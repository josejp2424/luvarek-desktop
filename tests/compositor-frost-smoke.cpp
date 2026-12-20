// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project: a real backdrop edge must soften only inside the window.
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xcomposite.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <string>
#include <cmath>
using namespace std::chrono_literals;
int main(int argc,char** argv){
    const bool enabled=argc>1&&std::string(argv[1])=="--frost";
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    Window root=DefaultRootWindow(d),overlay=XCompositeGetOverlayWindow(d,root);
    Atom opacity=XInternAtom(d,"_NET_WM_WINDOW_OPACITY",False),square=XInternAtom(d,"_LUVAREK_SQUARE",False);
    auto set=[&](Window w,Atom a,unsigned long v){XChangeProperty(d,w,a,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&v),1);};
    auto make=[&](int x,int y,int w,int h,unsigned long color){XSetWindowAttributes a{};a.override_redirect=True;a.background_pixel=color;return XCreateWindow(d,root,x,y,w,h,0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);};
    Window left=make(0,0,320,480,0),right=make(320,0,320,480,0xffffff),front=make(220,100,200,220,0x606060);
    set(front,square,0);set(front,opacity,0xb3333333UL);
    XMapWindow(d,left);XMapWindow(d,right);XMapWindow(d,front);XSync(d,False);
    auto pixel=[&](int x,int y){XImage* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return -1;int p=int(XGetPixel(im,0,0)&255);XDestroyImage(im);return p;};
    auto waitFor=[&](auto predicate){auto end=std::chrono::steady_clock::now()+4s;do{if(predicate())return true;std::this_thread::sleep_for(25ms);}while(std::chrono::steady_clock::now()<end);return false;};
    auto edge=[&]{int a=pixel(319,180),b=pixel(320,180);return std::abs(a-b);};
    bool ok=waitFor([&]{int a=pixel(260,180),b=pixel(380,180);return a>=60&&a<=75&&b>=135&&b<=150&&pixel(319,50)==0&&pixel(320,50)==255&&(enabled?edge()<35:edge()>60);});
    if(!ok)std::cerr<<"Frost edge check: far="<<pixel(260,180)<<","<<pixel(380,180)<<" edge="<<pixel(319,180)<<","<<pixel(320,180)<<" outside="<<pixel(319,50)<<","<<pixel(320,50)<<'\n';
    // A fully opaque window must keep its exact color, even when Frost is on.
    set(front,opacity,0xffffffffUL);XSync(d,False);
    if(!waitFor([&]{return pixel(319,180)==96&&pixel(320,180)==96;})){std::cerr<<"Frost opaque-window check failed\n";ok=false;}
    // Background damage must propagate through the blur on the next frame.
    set(front,opacity,0xb3333333UL);XSetWindowBackground(d,right,0);XClearWindow(d,right);XSync(d,False);
    if(!waitFor([&]{return std::abs(pixel(319,180)-67)<=3&&std::abs(pixel(380,180)-67)<=3;})){std::cerr<<"Frost background update failed\n";ok=false;}
    // Docks and menus have an independent opacity control, not the normal-window setting.
    XDestroyWindow(d,front);XSync(d,False);
    Window dock=make(100,100,160,100,0x606060),menu=make(360,100,160,100,0x606060);
    Atom type=XInternAtom(d,"_NET_WM_WINDOW_TYPE",False);
    auto setType=[&](Window w,const char* name){unsigned long v=XInternAtom(d,name,False);XChangeProperty(d,w,type,XA_ATOM,32,PropModeReplace,reinterpret_cast<unsigned char*>(&v),1);};
    setType(dock,"_NET_WM_WINDOW_TYPE_DOCK");setType(menu,"_NET_WM_WINDOW_TYPE_POPUP_MENU");
    XMapWindow(d,dock);XMapWindow(d,menu);XSync(d,False);
    if(!waitFor([&]{const int expected=enabled?77:96;return std::abs(pixel(180,150)-expected)<=2&&std::abs(pixel(440,150)-expected)<=2;})){std::cerr<<"Frost dock/menu opacity failed\n";ok=false;}
    XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);
    if(ok)std::cout<<"Frost edge, clipping, opaque window and background update passed\n";
    return ok?0:2;
}
