// SPDX-License-Identifier: GPL-3.0-or-later
// Regression: Luvarek WM frames have override_redirect=1, unlike ordinary
// synthetic clients. Check the displayed pixels, not merely the spring model.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <string>

using namespace std::chrono_literals;
int main(int argc,char** argv){
    const bool enabled=argc>1&&std::string(argv[1])=="--elastic";
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    const Window root=DefaultRootWindow(d);
    const Window overlay=XCompositeGetOverlayWindow(d,root);
    const Atom square=XInternAtom(d,"_LUVAREK_SQUARE",False);
    auto red=[&](int x,int y){
        XImage* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);
        if(!im)return false;
        const auto p=XGetPixel(im,0,0)&0xffffff;XDestroyImage(im);
        return p==0xff0000;
    };
    auto waitFor=[&](auto predicate,auto timeout){
        const auto until=std::chrono::steady_clock::now()+timeout;
        do {if(predicate())return true;std::this_thread::sleep_for(4ms);}while(std::chrono::steady_clock::now()<until);
        return false;
    };
    // A frame plus a child, exactly the relevant reparenting characteristics of WM.
    auto exercise=[&](bool managed,bool squareValue,bool wantBend){
        XSetWindowAttributes a{};a.override_redirect=True;a.background_pixel=0xff0000;
        Window frame=XCreateWindow(d,root,80,80,260,240,0,CopyFromParent,InputOutput,
                                   CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);
        if(managed){unsigned long value=squareValue?1:0;XChangeProperty(d,frame,square,XA_CARDINAL,32,PropModeReplace,reinterpret_cast<unsigned char*>(&value),1);}
        Window child=XCreateSimpleWindow(d,frame,0,32,260,208,0,0,0xff0000);
        XMapWindow(d,child);XMapWindow(d,frame);XSync(d,False);
        bool ok=waitFor([&]{return red(100,200);},2s);
        // Repeat a move up to three times to tolerate scheduling on software GL.
        bool bent=false;
        for(int i=0;ok&&i<3;++i){
            XMoveWindow(d,frame,220,80);XSync(d,False);
            const auto until=std::chrono::steady_clock::now()+350ms;
            do {
                // x=212 lies outside both the new frame and its final geometry.
                // The old frame contains x=212, so also require a pixel only the
                // new frame can cover before accepting the deformed silhouette.
                if(red(450,280)&&red(212,280))bent=true;
                std::this_thread::sleep_for(4ms);
            }while(std::chrono::steady_clock::now()<until);
            std::this_thread::sleep_for(900ms);
            ok=red(450,280)&&!red(212,280);
            if(!ok||bent)break;
            XMoveWindow(d,frame,80,80);XSync(d,False);std::this_thread::sleep_for(1250ms);
        }
        XDestroyWindow(d,frame);XSync(d,False);
        ok=ok&&waitFor([&]{return !red(450,280);},2s);
        if(!ok||bent!=wantBend){std::cerr<<"Elastic pixels: managed="<<managed<<" square="<<squareValue<<" expected="<<wantBend<<" observed="<<bent<<" settled="<<ok<<'\n';return false;}
        return true;
    };
    const bool ok=exercise(true,false,enabled)&&exercise(false,false,false)&&exercise(true,true,false);
    XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);
    if(ok)std::cout<<"Elastic frame, popup, square and settled pixels passed\n";
    return ok?0:2;
}
