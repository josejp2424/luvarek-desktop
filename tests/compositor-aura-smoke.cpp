// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project regression: focus, theme accent, exclusion and off state.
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
    const bool enabled=argc>1&&std::string(argv[1])=="--aura";
    Display* d=XOpenDisplay(nullptr);if(!d)return 1;
    const Window root=DefaultRootWindow(d),overlay=XCompositeGetOverlayWindow(d,root);
    const Atom square=XInternAtom(d,"_LUVAREK_SQUARE",False),active=XInternAtom(d,"_NET_ACTIVE_WINDOW",False),color=XInternAtom(d,"_LUVAREK_AURA_COLOR",False);
    auto set=[&](Window w,Atom a,Atom type,unsigned long value){XChangeProperty(d,w,a,type,32,PropModeReplace,reinterpret_cast<unsigned char*>(&value),1);XSync(d,False);};
    auto pixel=[&](int x,int y){XImage* im=XGetImage(d,overlay,x,y,1,1,AllPlanes,ZPixmap);if(!im)return 0UL;auto p=XGetPixel(im,0,0)&0xffffffUL;XDestroyImage(im);return p;};
    auto waitFor=[&](auto f){auto until=std::chrono::steady_clock::now()+3s;do{if(f())return true;std::this_thread::sleep_for(15ms);}while(std::chrono::steady_clock::now()<until);return false;};
    auto frame=[&](int x,bool managed){XSetWindowAttributes a{};a.override_redirect=True;a.background_pixel=0x606060;Window w=XCreateWindow(d,root,x,100,170,180,0,CopyFromParent,InputOutput,CopyFromParent,CWOverrideRedirect|CWBackPixel,&a);if(managed)set(w,square,XA_CARDINAL,0);Window child=XCreateSimpleWindow(d,w,0,30,170,150,0,0,0x606060);XMapWindow(d,child);XMapWindow(d,w);XSync(d,False);return child;};
    auto one=frame(80,true),two=frame(360,true),popup=frame(80,false); // popup moved below the first frame
    Window rr=0,parent=0,*children=nullptr;unsigned n=0;XQueryTree(d,popup,&rr,&parent,&children,&n);if(children)XFree(children);XMoveWindow(d,parent,80,330);XSync(d,False);
    bool ok=waitFor([&]{return pixel(100,150)==0x606060&&pixel(400,150)==0x606060&&pixel(100,350)==0x606060;});
    set(root,active,XA_WINDOW,0);const auto base1=pixel(74,180),base2=pixel(354,180),basePopup=pixel(74,400);
    auto check=[&](const char* name,auto f){if(!enabled)std::this_thread::sleep_for(150ms);if(!waitFor(f)){std::cerr<<"Aura failed: "<<name<<'\n';ok=false;}};
    auto red=[](unsigned long p){return (p>>16&255)>90&&(p>>16&255)>(p>>8&255)+45;};
    auto blue=[](unsigned long p){return (p&255)>90&&(p&255)>(p>>16&255)+45;};
    set(root,color,XA_CARDINAL,0xff0000);set(root,active,XA_WINDOW,one);
    check("first focus",[&]{return (enabled?red(pixel(74,180)):pixel(74,180)==base1)&&pixel(354,180)==base2&&pixel(100,150)==0x606060;});
    set(root,color,XA_CARDINAL,0x0000ff);
    check("theme change",[&]{return enabled?blue(pixel(74,180)):pixel(74,180)==base1;});
    set(root,active,XA_WINDOW,two);
    check("focus transfer",[&]{return pixel(74,180)==base1&&(enabled?blue(pixel(354,180)):pixel(354,180)==base2);});
    set(root,active,XA_WINDOW,popup);
    check("popup excluded",[&]{return pixel(354,180)==base2&&pixel(74,400)==basePopup;});
    XCompositeReleaseOverlayWindow(d,root);XCloseDisplay(d);
    if(ok)std::cout<<"Aura focus, palette and exclusion passed\n";
    return ok?0:2;
}
