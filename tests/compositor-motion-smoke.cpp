// SPDX-License-Identifier: GPL-3.0-or-later
// Pixel-based animation test, only on a disposable X server.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <chrono>
#include <thread>
#include <iostream>
using namespace std::chrono_literals;
int main(){
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    auto root=DefaultRootWindow(d);auto overlay=XCompositeGetOverlayWindow(d,root);
    auto pixel=[&](int x,int y){auto* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return 0UL;auto p=XGetPixel(im,0,0)&0xffffff;XDestroyImage(im);return p;};
    auto red=[](unsigned long p){return int(p>>16);};
    auto pause=[](auto t){std::this_thread::sleep_for(t);};
    auto fail=[&](const char* label,unsigned long p){std::cerr<<label<<": "<<std::hex<<p<<'\n';return 2;};
    const auto bg=pixel(20,20);
    auto w=XCreateSimpleWindow(d,root,80,80,160,120,0,0,0xff0000);
    XMapWindow(d,w);XSync(d,False);pause(170ms);
    auto p=pixel(120,120);if(red(p)<=red(bg)||red(p)>=245)return fail("opening intermediate",p);
    pause(500ms);p=pixel(120,120);if(p!=0xff0000)return fail("opening end",p);
    XUnmapWindow(d,w);XSync(d,False);pause(170ms);
    p=pixel(120,120);if(red(p)<=red(bg)||red(p)>=245)return fail("unmap intermediate",p);
    pause(500ms);p=pixel(120,120);if(p!=bg)return fail("unmap end",p);
    XMapWindow(d,w);XSync(d,False);pause(650ms);if(pixel(120,120)!=0xff0000)return fail("restore",pixel(120,120));
    XDestroyWindow(d,w);XSync(d,False);pause(170ms);
    p=pixel(120,120);if(red(p)<=red(bg)||red(p)>=245)return fail("destroy intermediate",p);
    pause(500ms);if(pixel(120,120)!=bg)return fail("destroy end",pixel(120,120));
    XSetWindowAttributes a{};a.override_redirect=True;a.background_pixel=0x00ff00;
    w=XCreateWindow(d,root,80,80,160,120,0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);
    XMapWindow(d,w);XSync(d,False);pause(170ms);if(pixel(120,120)!=0x00ff00)return fail("popup must not fade",pixel(120,120));
    XDestroyWindow(d,w);XSync(d,False);pause(170ms);if(pixel(120,120)!=bg)return fail("popup close",pixel(120,120));
    // Workspace switch should not leave a fading image from another workspace.
    w=XCreateSimpleWindow(d,root,80,80,160,120,0,0,0xff0000);XMapWindow(d,w);XSync(d,False);pause(650ms);
    const auto atom=XInternAtom(d,"_NET_CURRENT_DESKTOP",False);unsigned long desk=1;
    XGrabServer(d);XUnmapWindow(d,w);XChangeProperty(d,root,atom,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&desk),1);XUngrabServer(d);XSync(d,False);pause(170ms);
    if(pixel(120,120)!=bg)return fail("workspace switch",pixel(120,120));
    XDestroyWindow(d,w);XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);
    std::cout<<"Opening, unmap, restore, destroy fades, popup exclusion and workspace switch passed\n";return 0;
}
