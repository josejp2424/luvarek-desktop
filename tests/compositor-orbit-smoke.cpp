// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise both directions and cancellation on an isolated X server.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <string>
using namespace std::chrono_literals;
int main(int argc,char**argv){
    bool effect=argc<2||std::string(argv[1])!="plain";
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    Window root=DefaultRootWindow(d),overlay=XCompositeGetOverlayWindow(d,root);
    int s=DefaultScreen(d),w=DisplayWidth(d,s),h=DisplayHeight(d,s);
    auto atom=XInternAtom(d,"_NET_CURRENT_DESKTOP",False);
    auto number=XInternAtom(d,"_NET_NUMBER_OF_DESKTOPS",False);unsigned long n=2;XChangeProperty(d,root,number,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&n),1);
    Window a=XCreateSimpleWindow(d,root,0,0,w,h,0,0,0xff0000),b=XCreateSimpleWindow(d,root,0,0,w,h,0,0,0x00ff00);
    auto pause=[](auto t){std::this_thread::sleep_for(t);};
    auto change=[&](unsigned long desk){XGrabServer(d);XUnmapWindow(d,desk?a:b);XMapWindow(d,desk?b:a);XChangeProperty(d,root,atom,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&desk),1);XUngrabServer(d);XSync(d,False);};
    auto pixel=[&](int x,int y){auto* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return 0UL;auto p=XGetPixel(im,0,0)&0xffffff;XDestroyImage(im);return p;};
    auto isRed=[](unsigned long p){return (p>>16)>100&&((p>>8)&255)<30;};
    auto isGreen=[](unsigned long p){return ((p>>8)&255)>100&&(p>>16)<30;};
    auto fail=[](const char* label,unsigned long p,unsigned long q=0){std::cerr<<label<<": "<<std::hex<<p<<" / "<<q<<'\n';return 2;};
    change(0);pause(300ms);if(pixel(w/2,h/2)!=0xff0000)return fail("initial",pixel(w/2,h/2));
    for(unsigned long target:{1ul,0ul}){
        change(target);
        bool both=false,margin=false;
        for(int i=0;i<18;++i){pause(30ms);auto l=pixel(w/3,h/2),r=pixel(w*2/3,h/2),corner=pixel(8,8);
            if(isRed(l)&&isGreen(r))both=true;
            if(!isRed(corner)&&!isGreen(corner))margin=true;
        }
        if(effect&&(!both||!margin))return fail("missing 3D faces or background",both,margin);
        if(!effect&&(both||margin))return fail("unexpected effect in plain mode",both,margin);
        pause(300ms);auto p=pixel(w/2,h/2);if(p!=(target?0x00ff00ul:0xff0000ul))return fail("endpoint",p);
    }
    change(1);pause(120ms);change(0);pause(800ms);if(pixel(w/2,h/2)!=0xff0000)return fail("rapid reversal",pixel(w/2,h/2));
    change(1);pause(800ms);if(pixel(w/2,h/2)!=0x00ff00)return fail("post-reversal",pixel(w/2,h/2));
    XDestroyWindow(d,a);XDestroyWindow(d,b);XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);
    std::cout<<(effect?"Both projected cube faces, margins, endpoints and rapid reversal passed":"Plain workspace changes passed")<<'\n';return 0;
}
