// SPDX-License-Identifier: GPL-3.0-or-later
// Original isolated X11 gesture fixture. XTEST is loaded only for tests.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/Xcomposite.h>
#include <dlfcn.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <array>
#include <string>
using namespace std::chrono_literals;
int main(int argc,char** argv){
    bool enabled=argc<2||std::string(argv[1])!="plain";
    auto* lib=dlopen("libXtst.so.6",RTLD_NOW);if(!lib)return 77;
    auto key=reinterpret_cast<Bool(*)(Display*,unsigned,Bool,unsigned long)>(dlsym(lib,"XTestFakeKeyEvent"));
    auto button=reinterpret_cast<Bool(*)(Display*,unsigned,Bool,unsigned long)>(dlsym(lib,"XTestFakeButtonEvent"));
    auto motion=reinterpret_cast<Bool(*)(Display*,int,int,int,unsigned long)>(dlsym(lib,"XTestFakeMotionEvent"));
    auto query=reinterpret_cast<Bool(*)(Display*,int*,int*,int*,int*)>(dlsym(lib,"XTestQueryExtension"));
    if(!key||!button||!motion||!query)return 77;
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    int ev,err,maj,min;if(!query(d,&ev,&err,&maj,&min))return 77;
    Window root=DefaultRootWindow(d),overlay=XCompositeGetOverlayWindow(d,root);
    int screen=DefaultScreen(d),w=DisplayWidth(d,screen),h=DisplayHeight(d,screen);
    auto current=XInternAtom(d,"_NET_CURRENT_DESKTOP",False),number=XInternAtom(d,"_NET_NUMBER_OF_DESKTOPS",False);
    XSelectInput(d,root,SubstructureRedirectMask|SubstructureNotifyMask);
    std::array<Window,4> windows{};std::array<unsigned long,4> colors{0xff0000,0x00ff00,0x0000ff,0xffff00};
    for(int i=0;i<4;++i){windows[i]=XCreateSimpleWindow(d,root,0,0,w,h,0,0,colors[i]);XSelectInput(d,windows[i],ButtonPressMask|ButtonReleaseMask);}
    Pixmap wallpaper=XCreatePixmap(d,root,w,h,DefaultDepth(d,screen));
    GC gc=XCreateGC(d,wallpaper,0,nullptr);XSetForeground(d,gc,0xc020d0);XFillRectangle(d,wallpaper,gc,0,0,w,h);XFreeGC(d,gc);
    auto wallpaperAtom=XInternAtom(d,"_XROOTPMAP_ID",False);
    XChangeProperty(d,root,wallpaperAtom,XA_PIXMAP,32,PropModeReplace,reinterpret_cast<unsigned char*>(&wallpaper),1);
    unsigned long n=4;XChangeProperty(d,root,number,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&n),1);
    auto pause=[](auto t){std::this_thread::sleep_for(t);};
    auto change=[&](unsigned long desk){XGrabServer(d);for(int i=0;i<4;++i)if(i!=int(desk))XUnmapWindow(d,windows[i]);XMapWindow(d,windows[desk]);XChangeProperty(d,root,current,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&desk),1);XUngrabServer(d);XSync(d,False);};
    auto pixel=[&](int x,int y){auto* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return 0UL;auto p=XGetPixel(im,0,0)&0xffffff;XDestroyImage(im);return p;};
    auto keys=[&](Bool down){key(d,XKeysymToKeycode(d,XK_Control_L),down,0);key(d,XKeysymToKeycode(d,XK_Alt_L),down,0);XSync(d,False);};
    auto start=[&](){motion(d,screen,w/2,h/2,0);keys(True);button(d,1,True,0);XSync(d,False);pause(250ms);};
    auto move=[&](int dx,int dy=0){motion(d,screen,w/2+dx,h/2+dy,0);XSync(d,False);pause(250ms);};
    auto release=[&](){button(d,1,False,0);keys(False);XSync(d,False);pause(200ms);};
    auto request=[&](){int target=-1;while(XPending(d)){XEvent e;XNextEvent(d,&e);if(e.type==ClientMessage&&e.xclient.message_type==current&&e.xclient.format==32)target=int(e.xclient.data.l[0]);}return target;};
    auto fail=[&](const char* label){std::cerr<<label<<" center="<<std::hex<<pixel(w/2,h/2)<<" corner="<<pixel(8,8)<<'\n';return 2;};
    change(0);pause(700ms);request();
    if(enabled){
        start();move(-int(w*.20),0);auto p=pixel(w/2,h/2);
        if((p>>16)<90||((p>>8)&255)>55||(p&255)<100)return fail("unvisited wallpaper");
        move(-int(w*.20),int(h*.30));
        auto* im=XGetImage(d,overlay,0,0,w,h,AllPlanes,ZPixmap);if(!im)return fail("cap readback");
        int logo=0;for(int y=0;y<h;++y)for(int x=0;x<w;++x){auto color=XGetPixel(im,x,y)&0xffffff;if(color==0xa1c124)++logo;}
        XDestroyImage(im);if(logo<15)return fail("upper cap logo");
        auto esc=XKeysymToKeycode(d,XK_Escape);key(d,esc,True,0);key(d,esc,False,0);XSync(d,False);pause(200ms);release();
        if(request()!=-1)return fail("wallpaper gesture cancel");
    }
    for(int desk:{0,1,2,3,0}){change(desk);pause(1000ms);if(pixel(w/2,h/2)!=colors[desk])return fail("workspace preparation");}request();
    start();auto corner=pixel(8,8);if(enabled?(corner==colors[0]):(corner!=colors[0]))return fail("gesture activation");
    move(-int(w*.20),40);auto p=pixel(w/2,h/2);if(enabled&&(((p>>8)&255)<100||(p>>16)>30))return fail("cached green face");
    release();int target=request();if(target!=(enabled?1:-1))return fail("forward selection");
    if(enabled){change(target);pause(400ms);if(pixel(w/2,h/2)!=colors[1])return fail("forward endpoint");
        start();move(int(w*.20));release();target=request();if(target!=0)return fail("reverse selection");change(target);pause(400ms);
        start();move(-int(w*.20));auto esc=XKeysymToKeycode(d,XK_Escape);key(d,esc,True,0);key(d,esc,False,0);XSync(d,False);pause(250ms);release();if(request()!=-1||pixel(w/2,h/2)!=colors[0])return fail("Escape cancellation");
        start();move(int(w*.20));release();target=request();if(target!=3)return fail("wraparound selection");change(target);pause(400ms);if(pixel(w/2,h/2)!=colors[3])return fail("wrap endpoint");
    }
    // Verify keyboard and pointer are released after completion/cancellation.
    if(XGrabPointer(d,root,False,ButtonPressMask,GrabModeAsync,GrabModeAsync,None,None,CurrentTime)!=GrabSuccess)return fail("pointer still grabbed");
    XUngrabPointer(d,CurrentTime);
    if(XGrabKeyboard(d,root,False,GrabModeAsync,GrabModeAsync,CurrentTime)!=GrabSuccess)return fail("keyboard still grabbed");
    XUngrabKeyboard(d,CurrentTime);
    for(auto window:windows)XDestroyWindow(d,window);
    XDeleteProperty(d,root,wallpaperAtom);XFreePixmap(d,wallpaper);XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);dlclose(lib);
    std::cout<<(enabled?"Interactive cube, cached face, both directions, wrap and Escape passed":"Inactive gesture and normal pointer passed")<<'\n';return 0;
}
