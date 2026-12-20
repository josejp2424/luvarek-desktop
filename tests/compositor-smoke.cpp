// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic X11 clients; run only on a disposable X server.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <iostream>
#include <string>
#include <unistd.h>
int main(int argc,char** argv){
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    auto root=DefaultRootWindow(d);auto w=XCreateSimpleWindow(d,root,80,80,160,120,0,0,0xff0000);
    XMapWindow(d,w);XSync(d,False);usleep(400000);
    Window overlay=XCompositeGetOverlayWindow(d,root);
    auto pixel=[&](int x,int y){XImage* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return 0UL;auto p=XGetPixel(im,0,0);XDestroyImage(im);return p&0xffffff;};
    if(pixel(120,120)!=0xff0000||pixel(80,80)==0xff0000)return 2;
    if(argc>1&&std::string(argv[1])=="--shader"){
        bool intermediate=false;
        for(int y=80;y<92;++y)for(int x=80;x<92;++x){auto r=(pixel(x,y)>>16)&255;if(r>35&&r<245)intermediate=true;}
        auto nearShadow=pixel(160,77),farShadow=pixel(160,65),background=pixel(10,10);
        if(!intermediate||nearShadow>=background||farShadow!=background){std::cerr<<"Shader edge or shadow mismatch: "<<intermediate<<" "<<std::hex<<nearShadow<<" "<<farShadow<<" "<<background<<"\n";return 9;}
        std::cout<<"GLSL antialiased coverage and analytic shadow passed\n";
    }
    // The overlay must not steal pointer input from the real window.
    XWarpPointer(d,None,root,0,0,0,0,120,120);XSync(d,False);Window rr=0,child=0;int rx,ry,wx,wy;unsigned int mods;
    if(!XQueryPointer(d,root,&rr,&child,&rx,&ry,&wx,&wy,&mods)||child!=w)return 6;
    GC gc=XCreateGC(d,w,0,nullptr);XSetForeground(d,gc,0x00ff00);XFillRectangle(d,w,gc,0,0,160,120);XSync(d,False);usleep(400000);
    if(pixel(120,120)!=0x00ff00)return 3;
    // Asymmetric texture: ensure GLX pixmap orientation matches X coordinates.
    XSetForeground(d,gc,0x0000ff);XFillRectangle(d,w,gc,0,0,160,35);XSync(d,False);usleep(250000);
    if(pixel(120,95)!=0x0000ff||pixel(120,160)!=0x00ff00){std::cerr<<"Texture orientation mismatch: "<<std::hex<<pixel(120,95)<<" / "<<pixel(120,160)<<"\n";return 8;}
    XSetForeground(d,gc,0x00ff00);XFillRectangle(d,w,gc,0,0,160,120);XSync(d,False);usleep(250000);
    auto opacity=XInternAtom(d,"_NET_WM_WINDOW_OPACITY",False);unsigned long half=0x7fffffff;
    XChangeProperty(d,w,opacity,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&half),1);XSync(d,False);usleep(400000);
    auto blended=pixel(120,120);if(blended==0x00ff00||((blended>>8)&255)<100||((blended>>8)&255)>180)return 7;
    XMoveResizeWindow(d,w,200,100,200,150);XSync(d,False);usleep(400000);if(pixel(120,120)==blended)return 4;
    XDestroyWindow(d,w);XFreeGC(d,gc);XSync(d,False);usleep(250000);if(pixel(250,140)!=pixel(10,10))return 5;
    XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);std::cout<<"Compositor pixels, damage, opacity, geometry and pointer passthrough passed\n";return 0;
}
