// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: original X11 composition implementation.
//
// 0.1.4-29 engine notes
//  * Window state (stacking, geometry, properties) is cached and updated from X events.
//    A frame performs no XQueryTree and no property reads.
//  * XRender frames are partial: damage is accumulated in a server-side XFixes region,
//    only that region is redrawn into the persistent back buffer and copied to the
//    overlay, and pixels hidden behind opaque windows are clipped away (no overdraw).
//  * The frame interval follows the fastest active monitor (XRandR).
//  * A solid window covering the whole screen (games, video) can be unredirected so it
//    is shown by the X server without composition.
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shapeconst.h>
#include <X11/extensions/Xrender.h>
#ifdef LUVAREK_HAVE_XRANDR
#include <X11/extensions/Xrandr.h>
#endif
#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <unordered_map>
#include <vector>
#include <chrono>
#include <cerrno>
#include <memory>
#include "xerror_trap.hpp"
#include "elastic.hpp"
#include "dust.hpp"
#include "motion_fx.hpp"
#ifdef LUVAREK_HAVE_GL
#include "gl_backend.hpp"
#ifdef LUVAREK_ORBIT_QT_WALLPAPER
#include "orbit_wallpaper.hpp"
#endif
#endif

namespace {
volatile std::sig_atomic_t quitting=0;
void stop(int){quitting=1;}
using Clock=std::chrono::steady_clock;
struct Options { int radius=12; double opacity=1.; bool shadow=true, motion=false; int duration=180; luvarek_motion::Style openStyle{},closeStyle{},minStyle{},restoreStyle{}; bool openGL=false, orbit=false; int orbitDuration=320; bool orbitDrag=false; int orbitSensitivity=100; bool unredirect=true; bool elastic=false; int elasticStrength=100; bool aura=false; int auraStrength=65; bool frost=false; int frostRadius=8,frostStrength=100,frostOpacity=90,frostShellOpacity=90; bool dust=false; int dustDuration=550,dustCount=768,dustSize=100,dustSpeed=100; luvarek_dust::Style dustStyle=luvarek_dust::Style::dust; };
constexpr int shadowPad=12;
struct Box { int x1=0,y1=0,x2=0,y2=0; bool empty()const{return x2<=x1||y2<=y1;}
    void add(const Box& b){if(b.empty())return;if(empty()){*this=b;return;}x1=std::min(x1,b.x1);y1=std::min(y1,b.y1);x2=std::max(x2,b.x2);y2=std::max(y2,b.y2);}
    bool intersects(const Box& b)const{return !empty()&&!b.empty()&&x1<b.x2&&b.x1<x2&&y1<b.y2&&b.y1<y2;}
    bool contains(const Box& b)const{return !empty()&&b.x1>=x1&&b.y1>=y1&&b.x2<=x2&&b.y2<=y2;} };
inline Box box(int x,int y,int w,int h){return {x,y,x+w,y+h};}
struct Surface {
    // Cached from events.
    int gx=0,gy=0,gw=0,gh=0,bw=0; bool viewable=false, inputOnly=false, overrideRedirect=false; Visual* xvisual=nullptr;
    bool desktopType=false, dockType=false, menuType=false, tooltipType=false, managedFrame=false, squareProp=false, bareProp=false, noFrost=false, fullState=false; unsigned long opacityProp=0xffffffffUL;
    // Render state.
    Damage damage=0; Pixmap pix=0; Picture picture=0; int width=0,height=0; VisualID visual=0; bool alpha=false;
    int x=0,y=0,radius=0,glRetries=0; bool shadow=false, eligible=false, seen=false, aura=false, closing=false, everShown=false; luvarek_motion::Style entranceStyle{};
    double opacity=1., visibility=1.; Clock::time_point born{};
    ElasticSpring spring;
    Box drawn; bool hasDrawn=false; double drawnAlpha=-1; int drawnRadius=-1; bool drawnShadow=false;
};
struct Ghost { Window window=0; Surface surface; Clock::time_point start; std::vector<Window> above; bool drawn=false, dust=false; luvarek_motion::Style style{}; Box drawnBox; };
class Engine {
    Display* d=nullptr; int screen=0, damageEvent=0, randrEvent=-1; Window root=0, owner=0, overlay=0;
    Atom selection=0, activeAtom=0, opacityAtom=0, typeAtom=0, dockAtom=0, desktopAtom=0, menuAtom=0, popupMenuAtom=0, dropdownMenuAtom=0, tooltipAtom=0, squareAtom=0, bareAtom=0, noFrostAtom=0, stateAtom=0, fullAtom=0, rootPixmapAtom=0, currentDesktopAtom=0, desktopCountAtom=0, auraColorAtom=0, closeEffectAtom=0;
    unsigned auraColor=0xa1c124;
    bool redirected=false, owns=false; int width=0,height=0,rootDepth=0; Pixmap back=0; Picture output=0, buffer=0, black=0;
    XRenderPictFormat* a8=nullptr; XRenderPictFormat* rootFormat=nullptr;
    std::unordered_map<Window,Surface> surfaces;
    std::vector<Window> order; // stacking order, bottom to top (all top-level windows)
    std::unordered_map<Damage,Window> damageOwner;
    // Cached root state.
    Window active=0, activeFrame=0; unsigned long curDesktop=0, desktopTotal=0; Pixmap rootPixmap=0; bool rootPixmapOk=false; int rootPixW=0,rootPixH=0; Picture rootPicture=0;
    // Accumulated damage: server region (exact) + client bounding box (for culling decisions).
    XserverRegion dirtyRegion=0; Box dirtyBox; bool fullDamage=true;
    std::chrono::microseconds frameInterval{16667};
    bool unredirected=false; Clock::time_point candidateSince{};
    struct Mask { Pixmap pix=0; Picture pic=0; };
    struct MaskKey { int w,h,r,a; bool shadow; bool operator==(const MaskKey&) const = default; };
    struct Hash { size_t operator()(const MaskKey& k) const {size_t n=k.w; for(int v:{k.h,k.r,k.a,int(k.shadow)}) n=n*1315423911u+unsigned(v);return n;} };
    std::unordered_map<MaskKey,Mask,Hash> masks;
    Options opt;
    long frames=0;
#ifdef LUVAREK_HAVE_GL
    std::unique_ptr<NativeGL> gl;
    Clock::time_point orbitStart{}; int orbitDirection=1;
    bool dragGrabbed=false, dragging=false, dragBlocked=false, wallpaperFromFile=false;
    Pixmap orbitRootWallpaper=0;
    // Root pixmap texture is cached until _XROOTPMAP_ID changes (no GLX pixmap churn per frame).
    Pixmap glRootPixmap=0, badRootPixmap=0;
    bool forceWallpaperReload=false;
    // Recovery: a bad frame is retried; only repeated failures fall back to XRender,
    // and the GL renderer is restarted later instead of being lost for the session.
    static constexpr int maxFrameFailures=8, maxRestarts=3;
    int glFailures=0, glRestarts=0; Clock::time_point glRetryAt{}, glRestoredAt{};
    void dropRootTexture(){if(gl&&glRootPixmap)gl->forget(glRootPixmap);glRootPixmap=0;}
    bool startGL(){
        gl=std::make_unique<NativeGL>(d,screen);
        if(!gl->init(overlay,width,height,opt.frost)){gl.reset();return false;}
        if(opt.elastic&&!gl->elasticReady())std::cerr<<"Luvarek Elastic unavailable: GLSL is required\n";
        if(opt.dust&&!gl->elasticReady())std::cerr<<"Luvarek Dust unavailable: GLSL is required\n";
        if(opt.frost&&!gl->frostReady())std::cerr<<"Luvarek Frost unavailable: GLSL backdrop filter is required\n";
        if(opt.aura&&!gl->elasticReady())std::cerr<<"Luvarek Aura unavailable: GLSL is required\n";
        glRootPixmap=badRootPixmap=0;orbitRootWallpaper=0;wallpaperFromFile=false;forceWallpaperReload=true;glFailures=0;orbitStart={};commitDesktop=-1;fullDamage=true;
        return true;
    }
    void scheduleGLRestart(){
        if(glRestarts>=maxRestarts){std::cerr<<"OpenGL restart limit reached; staying on XRender until the compositor is restarted\n";glRetryAt={};return;}
        const int seconds=5<<glRestarts;glRetryAt=Clock::now()+std::chrono::seconds(seconds);
        std::cerr<<"OpenGL will be retried in "<<seconds<<" s\n";
    }
    void retryGL(Clock::time_point now){
        if(gl||!opt.openGL||glRetryAt==Clock::time_point{}||now<glRetryAt)return;
        glRetryAt={};++glRestarts;
        if(startGL()){glRestoredAt=now;std::cerr<<"OpenGL renderer restored ("<<glRestarts<<"/"<<maxRestarts<<")\n";installDrag();}
        else{std::cerr<<"OpenGL restart failed\n";scheduleGLRestart();}
    }
    int dragX=0,dragY=0,dragCount=0,dragDesktop=0,dragW=0,dragH=0;
    double dragSteps=0,dragTilt=0;
    Clock::time_point dragActivity{},commitDeadline{}; int commitDesktop=-1;
    std::vector<unsigned> dragModifiers;
    void ungrabDrag(){if(!d)return;if(dragging){XUngrabPointer(d,CurrentTime);XUngrabKeyboard(d,CurrentTime);dragging=false;}if(dragGrabbed){for(auto m:dragModifiers)XUngrabButton(d,Button1,m,root);dragGrabbed=false;}XFlush(d);}
    void installDrag(){
        if(!gl||!opt.orbit||!opt.orbitDrag)return;
        unsigned locks=LockMask;auto* map=XGetModifierMapping(d);
        if(map){for(int i=0;i<8;++i)for(int j=0;j<map->max_keypermod;++j){auto code=map->modifiermap[i*map->max_keypermod+j];if(code&&(code==XKeysymToKeycode(d,XK_Num_Lock)||code==XKeysymToKeycode(d,XK_Scroll_Lock)))locks|=1u<<i;}XFreeModifiermap(map);}
        locks&=~(ControlMask|Mod1Mask);dragModifiers.clear();
        for(unsigned subset=locks;;subset=(subset-1)&locks){dragModifiers.push_back(ControlMask|Mod1Mask|subset);if(!subset)break;}
        luvarek_x::Trap trap(d);for(auto m:dragModifiers)XGrabButton(d,Button1,m,root,False,ButtonPressMask|ButtonReleaseMask|PointerMotionMask,GrabModeSync,GrabModeAsync,None,None);
        dragGrabbed=true;if(trap.failed()){ungrabDrag();std::cerr<<"Orbit mouse shortcut unavailable (grab conflict)\n";}
    }
    void finishDrag(bool commit,Time time){
        if(!dragging)return;
        dragging=false;XUngrabPointer(d,time);XUngrabKeyboard(d,time);
        if(commit&&first(root,currentDesktopAtom,XA_CARDINAL)==unsigned(dragDesktop)&&first(root,desktopCountAtom,XA_CARDINAL)==unsigned(dragCount)){
            int target=OrbitDrag::target(dragDesktop,dragCount,dragSteps);
            if(target!=dragDesktop){commitDesktop=target;commitDeadline=Clock::now()+std::chrono::milliseconds(1000);XEvent e{};e.xclient.type=ClientMessage;e.xclient.window=root;e.xclient.message_type=currentDesktopAtom;e.xclient.format=32;e.xclient.data.l[0]=target;e.xclient.data.l[1]=time;XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&e);}
        }
        XFlush(d);
    }
    void moveDrag(int x,int y){dragSteps=std::clamp((double(dragX)-x)/std::max(40.,dragW*.8/std::max(4,dragCount))*opt.orbitSensitivity/100.,-24.,24.);dragTilt=std::clamp((double(y)-dragY)/std::max(80.,dragH*.55),-.50,.50);dragActivity=Clock::now();}
    bool dragEvent(XEvent& e){
        if(e.type==MappingNotify){XRefreshKeyboardMapping(&e.xmapping);if(dragGrabbed){ungrabDrag();installDrag();return true;}}
        if(e.type==ButtonPress&&e.xbutton.button==Button1&&dragGrabbed){
            auto n=first(root,desktopCountAtom,XA_CARDINAL),cur=first(root,currentDesktopAtom,XA_CARDINAL);
            if(!gl||unredirected||dragBlocked||orbitStart!=Clock::time_point{}||n<4||n>12||cur>=n||!gl->dragReady(width,height,int(n),int(cur))||XGrabKeyboard(d,root,False,GrabModeAsync,GrabModeAsync,e.xbutton.time)!=GrabSuccess){XAllowEvents(d,ReplayPointer,e.xbutton.time);XFlush(d);return true;}
            for(auto& [w,s]:surfaces){(void)w;s.spring.reset();}
            dragging=true;dragX=e.xbutton.x_root;dragY=e.xbutton.y_root;dragW=width;dragH=height;dragCount=int(n);dragDesktop=int(cur);dragSteps=dragTilt=0;dragActivity=Clock::now();XAllowEvents(d,AsyncPointer,e.xbutton.time);XFlush(d);return true;
        }
        if(!dragging)return false;
        if(e.type==MotionNotify){moveDrag(e.xmotion.x_root,e.xmotion.y_root);return true;}
        if(e.type==ButtonRelease&&e.xbutton.button==Button1){moveDrag(e.xbutton.x_root,e.xbutton.y_root);finishDrag(true,e.xbutton.time);return true;}
        if(e.type==KeyPress&&XLookupKeysym(&e.xkey,0)==XK_Escape){finishDrag(false,e.xkey.time);return true;}
        return false;
    }
#endif
    std::vector<Window> lastStack;
    std::vector<Ghost> ghosts;
    bool running=false, animating=false;
    unsigned long desktop=0;
    Pixmap scratchPixmap=0; Picture scratch=0; int scratchW=0,scratchH=0;
    bool usingGL()const{
#ifdef LUVAREK_HAVE_GL
        return gl!=nullptr;
#else
        return false;
#endif
    }
    double progress(Clock::time_point start,Clock::time_point now) const {
        const double t=std::clamp(std::chrono::duration<double,std::milli>(now-start).count()/opt.duration,0.,1.);
        return t*t*(3.-2.*t); // smoothstep; no physical movement or changed hit areas
    }
    // ---- damage bookkeeping -------------------------------------------------------
    void damageBox(const Box& b){
        if(fullDamage||b.empty())return;
        Box c{std::max(b.x1,0),std::max(b.y1,0),std::min(b.x2,width),std::min(b.y2,height)};if(c.empty())return;
        dirtyBox.add(c);XRectangle r{short(c.x1),short(c.y1),static_cast<unsigned short>(c.x2-c.x1),static_cast<unsigned short>(c.y2-c.y1)};
        XserverRegion t=XFixesCreateRegion(d,&r,1);XFixesUnionRegion(d,dirtyRegion,dirtyRegion,t);XFixesDestroyRegion(d,t);
    }
    static Box extents(const Surface& s){const int p=s.shadow?shadowPad:0;return box(s.x-p,s.y-p,s.width+2*p,s.height+2*p);}
    Box geometryExtents(const Surface& s)const{const int p=opt.shadow?shadowPad:0;return box(s.gx-p,s.gy-p,s.gw+2*s.bw+2*p,s.gh+2*s.bw+2*p);}
    void damageWindow(const Surface& s){damageBox(geometryExtents(s));if(s.hasDrawn)damageBox(s.drawn);}
    void clearDamage(){XFixesSetRegion(d,dirtyRegion,nullptr,0);dirtyBox={};fullDamage=false;}
    // ---- cached window state ------------------------------------------------------
    std::vector<unsigned long> property(Window w,Atom a,Atom type){
        Atom actual=0;int fmt=0;unsigned long n=0,after=0;unsigned char* data=nullptr;
        std::vector<unsigned long> out;
        if(XGetWindowProperty(d,w,a,0,64,False,type,&actual,&fmt,&n,&after,&data)==Success && actual==type && fmt==32 && data){auto* p=reinterpret_cast<unsigned long*>(data);out.assign(p,p+n);} if(data) XFree(data);return out;
    }
    bool has(Window w,Atom a,Atom value){auto p=property(w,a,XA_ATOM);return std::find(p.begin(),p.end(),value)!=p.end();}
    unsigned long first(Window w,Atom a,Atom type,unsigned long def=0){auto p=property(w,a,type);return p.empty()?def:p.front();}
    void readProperty(Window w,Surface& s,Atom a){
        if(a==typeAtom||a==None){auto t=property(w,typeAtom,XA_ATOM);s.tooltipType=std::find(t.begin(),t.end(),tooltipAtom)!=t.end();s.desktopType=std::find(t.begin(),t.end(),desktopAtom)!=t.end();s.dockType=std::find(t.begin(),t.end(),dockAtom)!=t.end();s.menuType=std::find(t.begin(),t.end(),menuAtom)!=t.end()||std::find(t.begin(),t.end(),popupMenuAtom)!=t.end()||std::find(t.begin(),t.end(),dropdownMenuAtom)!=t.end();}
        if(a==opacityAtom||a==None)s.opacityProp=first(w,opacityAtom,XA_CARDINAL,0xffffffffUL)&0xffffffffUL;
        if(a==squareAtom||a==None){
            // WM state() writes this property even when its value is zero.
            // Presence distinguishes WM-owned override-redirect frames from menus.
            const auto square=property(w,squareAtom,XA_CARDINAL);
            s.managedFrame=!square.empty();s.squareProp=s.managedFrame&&square.front()!=0;
        }
        if(a==bareAtom||a==None)s.bareProp=first(w,bareAtom,XA_CARDINAL)!=0;
        if(a==noFrostAtom||a==None)s.noFrost=first(w,noFrostAtom,XA_CARDINAL)!=0;
        if(a==stateAtom||a==None)s.fullState=has(w,stateAtom,fullAtom);
    }
    bool elasticEligible(const Surface& s) const {
        const bool entire=s.gx<=0&&s.gy<=0&&s.gw+2*s.bw>=width&&s.gh+2*s.bw>=height;
        return elasticSurfaceEligible(s.overrideRedirect,s.managedFrame,s.desktopType||s.dockType,
                                      s.squareProp||s.bareProp||s.fullState,entire);
    }
    void raise(Window w,Window above){ // place w directly above 'above' (None = bottom)
        auto it=std::find(order.begin(),order.end(),w);if(it!=order.end())order.erase(it);
        if(above==None){order.insert(order.begin(),w);return;}
        auto pos=std::find(order.begin(),order.end(),above);
        if(pos==order.end())order.push_back(w);else order.insert(pos+1,w);
    }
    void addWindow(Window w,bool top){
        if(w==owner||w==overlay||surfaces.count(w))return;
        XWindowAttributes a{};if(!XGetWindowAttributes(d,w,&a))return;
        auto& s=surfaces[w];
        s.gx=a.x;s.gy=a.y;s.gw=a.width;s.gh=a.height;s.bw=a.border_width;s.inputOnly=a.c_class==InputOnly;s.overrideRedirect=a.override_redirect;s.xvisual=a.visual;
        if(top)order.push_back(w);else order.insert(order.begin(),w);
        if(s.inputOnly)return;
        XSelectInput(d,w,PropertyChangeMask);
        s.damage=XDamageCreate(d,w,XDamageReportNonEmpty);damageOwner[s.damage]=w;
        if(a.map_state==IsViewable)mapped(w,s);
    }
    void mapped(Window w,Surface& s){
        forgetGhost(w);s.viewable=true;s.seen=false;s.closing=false;s.spring.reset();readProperty(w,s,None);freePicture(s); // a remapped window has a new backing pixmap
        damageWindow(s);
    }
    void forgetWindow(Window w,bool destroyed,bool fade=true){
        auto it=surfaces.find(w);if(it==surfaces.end())return;
        damageWindow(it->second);
        if(it->second.viewable){if(destroyed)it->second.closing=true;retire(w,it->second,fade);}
        else if(destroyed)for(auto& g:ghosts)if(g.window==w&&!g.dust)g.style=opt.closeStyle;
        freePicture(it->second);
        if(it->second.damage){damageOwner.erase(it->second.damage);if(!destroyed)XDamageDestroy(d,it->second.damage);}
        surfaces.erase(it);
        order.erase(std::remove(order.begin(),order.end(),w),order.end());
        if(w==activeFrame)activeFrame=0;
    }
    Window childFrame(Window w){if(!w)return 0;for(int i=0;i<32;++i){Window rr=0,p=0,*children=nullptr;unsigned int n=0;if(!XQueryTree(d,w,&rr,&p,&children,&n))return 0;if(children)XFree(children);if(p==root)return w;if(!p||p==w)return 0;w=p;}return 0;}
    void updateActive(){
        const Window oldFrame=activeFrame;active=first(root,activeAtom,XA_WINDOW);activeFrame=childFrame(active);
        if(opt.opacity<1.&&oldFrame!=activeFrame){for(auto& [w,s]:surfaces)if(s.viewable)damageWindow(s);}
    }
    void updateRootPixmap(){
        if(rootPicture){XRenderFreePicture(d,rootPicture);rootPicture=0;}
        rootPixmap=first(root,rootPixmapAtom,XA_PIXMAP);rootPixmapOk=false;
        if(rootPixmap){Window rr;int x,y;unsigned int w,h,b,depth;rootPixmapOk=XGetGeometry(d,rootPixmap,&rr,&x,&y,&w,&h,&b,&depth)&&depth==unsigned(rootDepth);rootPixW=int(w);rootPixH=int(h);}
        if(rootPixmapOk){luvarek_x::Trap trap(d);XRenderPictureAttributes pa{};pa.repeat=True;rootPicture=XRenderCreatePicture(d,rootPixmap,rootFormat,CPRepeat,&pa);if(trap.failed()){rootPicture=0;rootPixmapOk=false;}}
        fullDamage=true;
    }
    void updateRefresh(){
#ifdef LUVAREK_HAVE_XRANDR
        double best=0;
        if(auto* res=XRRGetScreenResourcesCurrent(d,root)){
            for(int i=0;i<res->ncrtc;++i){auto* crtc=XRRGetCrtcInfo(d,res,res->crtcs[i]);if(!crtc)continue;
                if(crtc->mode)for(int m=0;m<res->nmode;++m){const auto& mode=res->modes[m];if(mode.id!=crtc->mode||!mode.hTotal||!mode.vTotal)continue;
                    double hz=double(mode.dotClock)/(double(mode.hTotal)*mode.vTotal);if(mode.modeFlags&RR_DoubleScan)hz/=2;if(mode.modeFlags&RR_Interlace)hz*=2;best=std::max(best,hz);}
                XRRFreeCrtcInfo(crtc);}
            XRRFreeScreenResources(res);}
        if(best>=24&&best<=500)frameInterval=std::chrono::microseconds(int64_t(1e6/best));
#endif
        std::cout<<"LUVAREK_COMPOSITOR_REFRESH "<<int(std::lround(1e6/double(frameInterval.count())))<<'\n';
    }
    // ---- unredirection of a solid full-screen window ------------------------------
    Window topWindow(){for(auto it=order.rbegin();it!=order.rend();++it){auto& s=surfaces[*it];if(s.viewable&&!s.inputOnly&&s.gw>0&&s.gh>0)return *it;}return 0;}
    bool unredirectCandidate(){
        if(!opt.unredirect||opt.orbit||!ghosts.empty())return false; // Orbit needs composed frames
#ifdef LUVAREK_HAVE_GL
        if(dragging||orbitStart!=Clock::time_point{})return false;
#endif
        const Window w=topWindow();if(!w)return false;auto& s=surfaces[w];
        if(s.desktopType||s.opacityProp!=0xffffffffUL||s.born!=Clock::time_point{})return false;
        auto* f=XRenderFindVisualFormat(d,s.xvisual);if(!f||f->direct.alphaMask)return false;
        return s.gx<=0&&s.gy<=0&&s.gx+s.gw+2*s.bw>=width&&s.gy+s.gh+2*s.bw>=height;
    }
    void freeAllPictures(){for(auto& [w,s]:surfaces){freePicture(s);s.hasDrawn=false;}clearGhosts();}
    void stopRedirect(){
        freeAllPictures();
        XCompositeUnredirectSubwindows(d,root,CompositeRedirectManual);XUnmapWindow(d,overlay);XFlush(d);
        unredirected=true;redirected=false;std::cout<<"LUVAREK_COMPOSITOR_UNREDIRECTED\n"<<std::flush;
    }
    bool startRedirect(){
        luvarek_x::Trap trap(d);XCompositeRedirectSubwindows(d,root,CompositeRedirectManual);XMapWindow(d,overlay);
        if(trap.failed()){std::cerr<<"Cannot redirect windows again\n";return false;}
        unredirected=false;redirected=true;candidateSince={};fullDamage=true;
        std::cout<<"LUVAREK_COMPOSITOR_REDIRECTED\n"<<std::flush;return true;
    }
    bool checkUnredirect(Clock::time_point now){
        const bool candidate=unredirectCandidate();
        if(unredirected){if(!candidate)return startRedirect();return true;}
        if(!candidate){candidateSince={};return true;}
        if(candidateSince==Clock::time_point{})candidateSince=now;
        else if(now-candidateSince>=std::chrono::milliseconds(300))stopRedirect();
        return true;
    }
    // ---- drawing --------------------------------------------------------------------
    void clearScratch(){if(scratch)XRenderFreePicture(d,scratch);if(scratchPixmap)XFreePixmap(d,scratchPixmap);scratch=0;scratchPixmap=0;scratchW=scratchH=0;}
    // A single reusable A8 picture avoids caching a full window mask for every frame.
    Picture attenuate(Picture base,int w,int h,double opacity){
        if(opacity>=.99999)return base;
        if(w<=0||h<=0||w>32740||h>32740||size_t(w)*size_t(h)>32u*1024u*1024u)return base;
        if(!scratch||w>scratchW||h>scratchH){clearScratch();scratchW=w;scratchH=h;scratchPixmap=XCreatePixmap(d,root,w,h,8);scratch=XRenderCreatePicture(d,scratchPixmap,a8,0,nullptr);}
        XRenderColor alpha{0,0,0,static_cast<unsigned short>(std::clamp(opacity,0.,1.)*65535)};
        if(base){XRenderComposite(d,PictOpSrc,base,None,scratch,0,0,0,0,0,0,w,h);XRenderFillRectangle(d,PictOpInReverse,scratch,&alpha,0,0,w,h);}
        else XRenderFillRectangle(d,PictOpSrc,scratch,&alpha,0,0,w,h);
        return scratch;
    }
    void clearGhosts(){for(auto& g:ghosts){damageBox(g.drawnBox);freePicture(g.surface);}ghosts.clear();}
    void forgetGhost(Window w){for(auto i=ghosts.begin();i!=ghosts.end();){if(i->window==w){damageBox(i->drawnBox);freePicture(i->surface);i=ghosts.erase(i);}else ++i;}}
    void retire(Window w,Surface& s,bool fade=true){
        s.spring.reset();s.aura=false;
        // A named pixmap stays valid after unmap; retain it only for a short bounded fade.
        bool particles=false;
#ifdef LUVAREK_HAVE_GL
        particles=opt.dust&&gl&&gl->elasticReady()&&s.closing&&s.managedFrame&&elasticEligible(s);
#endif
        if(fade&&(particles||(opt.motion&&s.eligible))&&s.picture&&s.visibility>0.02&&size_t(s.width)*size_t(s.height)<=8u*1024u*1024u){
            forgetGhost(w);size_t pixels=size_t(s.width)*size_t(s.height);
            for(const auto& g:ghosts)pixels+=size_t(g.surface.width)*size_t(g.surface.height);
            while(!ghosts.empty()&&(ghosts.size()>=6||pixels>8u*1024u*1024u)){pixels-=size_t(ghosts.front().surface.width)*size_t(ghosts.front().surface.height);damageBox(ghosts.front().drawnBox);freePicture(ghosts.front().surface);ghosts.erase(ghosts.begin());}
            Ghost g;g.window=w;g.surface=s;g.surface.damage=0;g.dust=particles;g.style=s.closing?opt.closeStyle:opt.minStyle;g.start=Clock::now();g.drawnBox=extents(s);
            auto pos=std::find(lastStack.begin(),lastStack.end(),w);if(pos!=lastStack.end())g.above.assign(pos+1,lastStack.end());
            s.picture=0;s.pix=0;ghosts.push_back(std::move(g));
        }
        freePicture(s);damageWindow(s);s.viewable=false;s.hasDrawn=false;s.seen=false;
    }
    // Returns false when the GL renderer could not draw this surface this frame.
    bool drawSurface(const Surface& s,double visibility,bool allowFrost=true,luvarek_motion::Pose motion={}){
#ifndef LUVAREK_HAVE_GL
        (void)allowFrost;(void)motion;
#endif
        if(visibility<=0.001)return true;
#ifdef LUVAREK_HAVE_GL
        if(gl){
            if(!s.pix)return false;
            if(!gl->elasticReady())motion={};
            const auto bend=motion.active()?ElasticSpring::Offset{}:s.spring.offset();
            if(s.shadow)gl->shadow(s.x,s.y,s.width,s.height,s.radius,visibility,bend,motion);
            if(s.aura)gl->aura(s.x,s.y,s.width,s.height,s.radius,visibility*s.opacity*opt.auraStrength/100.,auraColor,bend,motion);
            const bool entire=s.x<=0&&s.y<=0&&s.width>=width&&s.height>=height;
            const bool blur=allowFrost&&!motion.active()&&opt.frost&&!s.noFrost&&gl->frostReady()&&!s.desktopType&&!s.fullState&&!entire;
            auto r=gl->draw(s.pix,s.visual,s.alpha,s.x,s.y,s.width,s.height,s.radius,s.opacity*visibility,0,0,bend,blur?opt.frostRadius:0,opt.frostStrength,motion);
            // A visual GLX can never texture is a capability problem: fail the frame
            // (repeated failures lead to XRender) rather than leaving the window invisible.
            if(r==NativeGL::Draw::unsupported)gl->markFailed();
            if(r==NativeGL::Draw::ok&&roundedFrame(s)&&!motion.active()&&!bend.active())
                gl->frameCorners(s.pix,s.visual,s.alpha,s.x,s.y,s.width,s.height,s.radius,s.opacity*visibility);
            return r==NativeGL::Draw::ok;
        }
#endif
        if(!s.picture)return false;
        if(s.shadow){Picture m=mask(s.width,s.height,s.radius,65535,true);if(m){m=attenuate(m,s.width+2*shadowPad,s.height+2*shadowPad,visibility);XRenderComposite(d,PictOpOver,black,m,buffer,0,0,0,0,s.x-shadowPad,s.y-shadowPad,s.width+2*shadowPad,s.height+2*shadowPad);}}
        Picture m=s.radius?mask(s.width,s.height,s.radius,65535,false):None;
        // Fully opaque, unrounded surfaces are copied (Src) rather than blended.
        const double a=s.opacity*visibility;
        m=attenuate(m,s.width,s.height,a);
        XRenderComposite(d,(!m&&!s.alpha)?PictOpSrc:PictOpOver,s.picture,m,buffer,0,0,0,0,s.x,s.y,s.width,s.height);
        if(roundedFrame(s))frameCorners(s,a);
        return true;
    }
    // Rounding cuts the straight edges of a WM frame at the corners. The title bar
    // draws its own upper arc; the lower one has to be added here.
    static bool roundedFrame(const Surface& s){
        return s.managedFrame&&!s.squareProp&&!s.bareProp&&s.radius>1&&s.width>=2*s.radius&&s.height>=2*s.radius;
    }
    void frameCorners(const Surface& s,double opacity){
        const int r=s.radius,w=s.width,h=s.height;
        Pixmap colourPixmap=XCreatePixmap(d,root,1,1,32);
        XRenderPictureAttributes pa{};pa.repeat=True;
        Picture colour=XRenderCreatePicture(d,colourPixmap,XRenderFindStandardFormat(d,PictStandardARGB32),CPRepeat,&pa);
        XRenderComposite(d,PictOpSrc,s.picture,None,colour,0,h/2,0,0,0,0,1,1);
        // A 2 px ring: the rounded shape minus the same shape shrunk by two pixels.
        Pixmap ringPixmap=XCreatePixmap(d,root,w,h,8);
        Picture ring=XRenderCreatePicture(d,ringPixmap,a8,0,nullptr);
        XRenderColor zero{};XRenderFillRectangle(d,PictOpSrc,ring,&zero,0,0,w,h);
        rounded(ring,0,0,w,h,r,static_cast<unsigned short>(std::clamp(opacity,0.,1.)*65535),PictOpSrc);
        rounded(ring,2,2,w-4,h-4,r-2,0,PictOpSrc);
        for(int left:{0,w-r})
            XRenderComposite(d,PictOpOver,colour,ring,buffer,0,0,left,h-r,s.x+left,s.y+h-r,r,r);
        XRenderFreePicture(d,ring);XFreePixmap(d,ringPixmap);
        XRenderFreePicture(d,colour);XFreePixmap(d,colourPixmap);
    }
    // A closing image that cannot be drawn is simply dropped from the fade.
    double ghostProgress(const Ghost& g,Clock::time_point now)const{
        if(!g.dust)return progress(g.start,now);
        return std::clamp(std::chrono::duration<double,std::milli>(now-g.start).count()/opt.dustDuration,0.,1.);
    }
    void drawGhost(Ghost& g,Clock::time_point now){
        const auto t=ghostProgress(g,now);
        if(g.dust){
#ifdef LUVAREK_HAVE_GL
            auto& s=g.surface;
            if(gl&&s.visibility>0&&!gl->dust(s.pix,s.visual,s.alpha,s.x,s.y,s.width,s.height,s.radius,s.opacity*s.visibility,opt.dustCount,opt.dustSize,opt.dustSpeed,opt.dustStyle,t))s.visibility=0;
#endif
        }else if(!drawSurface(g.surface,g.surface.visibility*(1.-t),false,luvarek_motion::pose(g.style,g.surface.visibility*(1.-t))))g.surface.visibility=0;
        g.drawn=true;
    }
    void freePicture(Surface& s){
#ifdef LUVAREK_HAVE_GL
        if(gl&&s.pix)gl->forget(s.pix);
#endif
        if(s.picture)XRenderFreePicture(d,s.picture);
        if(s.pix)XFreePixmap(d,s.pix);
        s.picture=0;s.pix=0;}
    void clearMasks(){for(auto& [k,m]:masks){XRenderFreePicture(d,m.pic);XFreePixmap(d,m.pix);} masks.clear();}
    void clearBuffer(){if(buffer)XRenderFreePicture(d,buffer);if(back)XFreePixmap(d,back);buffer=0;back=0;}
    bool resize(){
        if(width<=0||height<=0)return false;
        if(buffer)return true;
        back=XCreatePixmap(d,root,width,height,rootDepth);buffer=XRenderCreatePicture(d,back,rootFormat,0,nullptr);fullDamage=true;return buffer!=0;
    }
    static int inset(int y,int h,int r){int dy=std::min(y,h-1-y);if(dy>=r)return 0;double v=r-dy-.5;return std::max(0,int(std::ceil(r-std::sqrt(std::max(0.,r*r-v*v))-.5)));}
    void rounded(Picture pic,int x,int y,int w,int h,int r,unsigned short alpha,int op){
        if(w<=0||h<=0)return;
        r=std::clamp(r,0,std::min(w,h)/2);XRenderColor c{0,0,0,alpha};
        if(!r){XRenderFillRectangle(d,op,pic,&c,x,y,w,h);return;}
        std::vector<XRectangle> rows;rows.reserve(2*r+1);
        for(int i=0;i<r;++i){int in=inset(i,h,r);rows.push_back({short(x+in),short(y+i),static_cast<unsigned short>(w-2*in),1});rows.push_back({short(x+in),short(y+h-1-i),static_cast<unsigned short>(w-2*in),1});}
        if(h>2*r)rows.push_back({short(x),short(y+r),static_cast<unsigned short>(w),static_cast<unsigned short>(h-2*r)});
        XRenderFillRectangles(d,op,pic,&c,rows.data(),int(rows.size()));
    }
    Picture mask(int w,int h,int r,int a,bool shadow){
        if(w<=0||h<=0||w>32740||h>32740)return 0;
        MaskKey k{w,h,r,a,shadow};if(auto it=masks.find(k);it!=masks.end())return it->second.pic;
        // Bound cache memory as well as entry count (A8 masks live on the X server).
        size_t bytes=0;for(const auto& [key,value]:masks){(void)value;bytes+=size_t(key.w+(key.shadow?24:0))*size_t(key.h+(key.shadow?24:0));}
        if(masks.size()>=48 || bytes+size_t(w+24)*size_t(h+24)>32u*1024u*1024u)clearMasks();
        const int pad=shadow?shadowPad:0;Mask m; m.pix=XCreatePixmap(d,root,w+2*pad,h+2*pad,8);m.pic=XRenderCreatePicture(d,m.pix,a8,0,nullptr);
        XRenderColor zero{};XRenderFillRectangle(d,PictOpSrc,m.pic,&zero,0,0,w+2*pad,h+2*pad);
        if(shadow){ // Original concentric falloff, outside the window silhouette.
            for(int spread=12;spread>=1;--spread){int distance=12-spread;unsigned short alpha=static_cast<unsigned short>(500+distance*distance*95);rounded(m.pic,pad-spread,pad-spread,w+2*spread,h+2*spread,r+spread,alpha,PictOpSrc);}
            rounded(m.pic,pad,pad,w,h,r,0,PictOpSrc);
        }else rounded(m.pic,0,0,w,h,r,static_cast<unsigned short>(a),PictOpSrc);
        masks.emplace(k,m);return m.pic;
    }
    // One drawable entry of the frame, bottom to top.
    struct Item { Surface* s=nullptr; Ghost* g=nullptr; Box ext; bool opaque=false; };
    // Opaque coverage of an item, as up to two rectangles (rounded corners excluded).
    static int opaqueRects(const Surface& s,XRectangle out[2]){
        const int r=s.radius;
        if(!r){out[0]={short(s.x),short(s.y),static_cast<unsigned short>(s.width),static_cast<unsigned short>(s.height)};return 1;}
        if(s.width<=2*r||s.height<=2*r)return 0;
        out[0]={short(s.x+r),short(s.y),static_cast<unsigned short>(s.width-2*r),static_cast<unsigned short>(s.height)};
        out[1]={short(s.x),short(s.y+r),static_cast<unsigned short>(s.width),static_cast<unsigned short>(s.height-2*r)};return 2;
    }
    // Prepares cached windows for this frame. Returns the drawable items in stacking order.
    std::vector<Item> prepare(Clock::time_point now,bool switched){
        std::vector<Item> items;std::vector<Window> stack;items.reserve(order.size()+ghosts.size());
        for(auto& g:ghosts)g.drawn=false;
        auto placeGhosts=[&](Window w){for(auto& g:ghosts)if(!g.drawn&&std::find(g.above.begin(),g.above.end(),w)!=g.above.end()){g.drawn=true;items.push_back({nullptr,&g,{},false});}};
        for(Window w:order){
            auto& s=surfaces[w];
            if(!s.viewable||s.inputOnly||s.gw<=0||s.gh<=0)continue;
            int ww=s.gw+2*s.bw,hh=s.gh+2*s.bw;
            if(!s.picture||s.width!=ww||s.height!=hh){
                freePicture(s);auto* format=XRenderFindVisualFormat(d,s.xvisual);if(!format)continue;
                luvarek_x::Trap trap(d);s.pix=XCompositeNameWindowPixmap(d,w);s.picture=XRenderCreatePicture(d,s.pix,format,0,nullptr);
                if(trap.failed()){freePicture(s);continue;}
                s.width=ww;s.height=hh;s.visual=XVisualIDFromVisual(s.xvisual);s.alpha=format->direct.alphaMask!=0;
                damageBox(box(s.gx-shadowPad,s.gy-shadowPad,ww+2*shadowPad,hh+2*shadowPad));
            }
            placeGhosts(w);stack.push_back(w);
            const bool background=s.desktopType||s.dockType;
            const bool square=background||s.squareProp||s.bareProp||s.fullState;
            const bool entire=s.gx<=0&&s.gy<=0&&ww>=width&&hh>=height;
            s.x=s.gx;s.y=s.gy;s.radius=(square||entire)?0:opt.radius;
            // Tooltips are small: a large radius would cut into their text.
            if(s.tooltipType)s.radius=std::min(s.radius,8);s.shadow=opt.shadow&&!square&&!entire;
            double opacity=double(s.opacityProp)/4294967295.;
            // Luvarek WM frames are override-redirect: managed frames still get inactive opacity,
            // unmanaged popups and menus do not (same rule as elasticEligible).
            if(elasticEligible(s)&&!s.menuType&&active&&w!=activeFrame&&w!=active)opacity*=opt.opacity;
#ifdef LUVAREK_HAVE_GL
            // Only normal windows and typed docks/menus receive added translucency.
            // Other surfaces keep their alpha; XRender fallback stays unchanged.
            if(opt.frost&&!s.noFrost&&gl&&gl->frostReady()&&!s.desktopType&&!s.fullState&&!entire){
                if(s.dockType||s.menuType)opacity*=opt.frostShellOpacity/100.;
                else if(elasticEligible(s))opacity*=opt.frostOpacity/100.;
            }
#endif
            s.opacity=std::clamp(opacity,0.,1.);
            s.aura=opt.aura&&usingGL()&&active&&(w==activeFrame||w==active)&&elasticEligible(s);
            s.eligible=elasticEligible(s)&&!s.menuType;
            if(!s.seen){s.seen=true;s.entranceStyle=s.everShown?opt.restoreStyle:opt.openStyle;s.everShown=true;if(opt.motion&&running&&!switched&&s.eligible)s.born=now;}
            if(switched||!s.eligible)s.born={};
            if(switched||!elasticEligible(s)||!usingGL())s.spring.reset();
            else if(s.spring.active()){s.spring.advance(now,ElasticSpring::limit(ww,hh));if(s.spring.active())animating=true;}
            s.visibility=s.born==Clock::time_point{}?1.:progress(s.born,now);
            if(s.visibility<1.)animating=true;else s.born={};
            // Any change in what this surface looks like on screen damages old and new extents.
            const Box ext=extents(s);const double alpha=s.opacity*s.visibility;
            if(!s.hasDrawn||!(s.drawn.x1==ext.x1&&s.drawn.y1==ext.y1&&s.drawn.x2==ext.x2&&s.drawn.y2==ext.y2)||std::abs(alpha-s.drawnAlpha)>1e-6||s.radius!=s.drawnRadius||s.shadow!=s.drawnShadow){
                if(s.hasDrawn){damageBox(s.drawn);}damageBox(ext);
            }
            s.drawn=ext;s.hasDrawn=true;s.drawnAlpha=alpha;s.drawnRadius=s.radius;s.drawnShadow=s.shadow;
            items.push_back({&s,nullptr,ext,!s.alpha&&alpha>=1.});
        }
        for(auto& g:ghosts)if(!g.drawn){g.drawn=true;items.push_back({nullptr,&g,{},false});}
        for(auto& it:items)if(it.g){it.ext=extents(it.g->surface);damageBox(it.ext);it.g->drawnBox=it.ext;} // fading: changes every frame
        lastStack=std::move(stack);
        return items;
    }
    void markSurfaceFailure(Surface& s,bool& retryFrame){
#ifdef LUVAREK_HAVE_GL
        if(gl&&gl->frameFailed())return; // the whole frame is being retried; not this surface's fault
#endif
        // Usually a window that was resized/unmapped between events and the draw:
        // name a fresh pixmap next frame and repaint soon (bounded, so no busy loop).
        freePicture(s);s.hasDrawn=false;if(++s.glRetries<=3)retryFrame=true;
    }
    // Partial XRender frame: clip every draw to (damage - opaque coverage above it).
    void paintXRender(std::vector<Item>& items,Clock::time_point now,bool& retryFrame){
        if(fullDamage){XRectangle all{0,0,static_cast<unsigned short>(width),static_cast<unsigned short>(height)};XFixesSetRegion(d,dirtyRegion,&all,1);dirtyBox=box(0,0,width,height);}
        if(dirtyBox.empty())return;
        const size_t n=items.size();std::vector<XserverRegion> clips(n,0);
        XserverRegion cover=XFixesCreateRegion(d,nullptr,0);std::vector<Box> coverBoxes;
        auto covered=[&](const Box& b){for(const auto& c:coverBoxes)if(c.contains(b))return true;return false;};
        for(size_t k=n;k-->0;){
            auto& it=items[k];const Box want{std::max(it.ext.x1,dirtyBox.x1),std::max(it.ext.y1,dirtyBox.y1),std::min(it.ext.x2,dirtyBox.x2),std::min(it.ext.y2,dirtyBox.y2)};
            if(!want.empty()&&!covered(want)){
                XRectangle r{short(it.ext.x1),short(it.ext.y1),static_cast<unsigned short>(it.ext.x2-it.ext.x1),static_cast<unsigned short>(it.ext.y2-it.ext.y1)};
                clips[k]=XFixesCreateRegion(d,&r,1);XFixesIntersectRegion(d,clips[k],clips[k],dirtyRegion);XFixesSubtractRegion(d,clips[k],clips[k],cover);
            }
            if(it.opaque&&it.s){XRectangle o[2];int m=opaqueRects(*it.s,o);if(m){XserverRegion t=XFixesCreateRegion(d,o,m);XFixesUnionRegion(d,cover,cover,t);XFixesDestroyRegion(d,t);for(int i=0;i<m;++i)coverBoxes.push_back(box(o[i].x,o[i].y,o[i].width,o[i].height));}}
        }
        if(!covered(dirtyBox)){
            XserverRegion bg=XFixesCreateRegion(d,nullptr,0);XFixesSubtractRegion(d,bg,dirtyRegion,cover);XFixesSetPictureClipRegion(d,buffer,0,0,bg);
            XRenderColor base{0x1515,0x1919,0x1c1c,0xffff};XRenderFillRectangle(d,PictOpSrc,buffer,&base,dirtyBox.x1,dirtyBox.y1,dirtyBox.x2-dirtyBox.x1,dirtyBox.y2-dirtyBox.y1);
            if(rootPicture)XRenderComposite(d,PictOpSrc,rootPicture,None,buffer,dirtyBox.x1,dirtyBox.y1,0,0,dirtyBox.x1,dirtyBox.y1,dirtyBox.x2-dirtyBox.x1,dirtyBox.y2-dirtyBox.y1);
            XFixesDestroyRegion(d,bg);
        }
        for(size_t k=0;k<n;++k){
            if(!clips[k])continue;
            XFixesSetPictureClipRegion(d,buffer,0,0,clips[k]);
            auto& it=items[k];
            if(it.g)drawGhost(*it.g,now);
            else if(drawSurface(*it.s,it.s->visibility))it.s->glRetries=0;else markSurfaceFailure(*it.s,retryFrame);
            XFixesDestroyRegion(d,clips[k]);
        }
        XFixesDestroyRegion(d,cover);
        XFixesSetPictureClipRegion(d,buffer,0,0,None);
        XFixesSetPictureClipRegion(d,output,0,0,dirtyRegion);
        XRenderComposite(d,PictOpSrc,buffer,None,output,dirtyBox.x1,dirtyBox.y1,0,0,dirtyBox.x1,dirtyBox.y1,dirtyBox.x2-dirtyBox.x1,dirtyBox.y2-dirtyBox.y1);
        XFixesSetPictureClipRegion(d,output,0,0,None);
        XFlush(d);
    }
    void paint(){
        if(!resize())return;
        const auto now=Clock::now();animating=false;bool retryFrame=false;
#ifdef LUVAREK_HAVE_GL
        if(gl){
            gl->begin(width,height);
            if(dragging){
                if(width==dragW&&height==dragH&&first(root,currentDesktopAtom,XA_CARDINAL)==unsigned(dragDesktop)&&first(root,desktopCountAtom,XA_CARDINAL)==unsigned(dragCount)&&gl->dragFrame(width,height,dragCount,dragDesktop,dragSteps,dragTilt)&&gl->end()){clearDamage();return;}
                finishDrag(false,CurrentTime);gl->begin(width,height);
            }
        }
#endif
        const auto current=curDesktop;
        const bool switched=running&&current!=desktop;
#ifdef LUVAREK_HAVE_GL
        if(switched&&gl&&opt.orbit){
            // A second switch during a transition cancels it instead of showing a stale desktop.
            const bool committed=commitDesktop==int(current)&&now<commitDeadline;
            commitDesktop=-1;
            if(committed){orbitStart={};}
            else if(orbitStart==Clock::time_point{}&&gl->orbitReady(width,height)){
                orbitDirection=current>desktop?1:-1;orbitStart=now;
            }else orbitStart={};
        }
#endif
        desktop=current;
        if(switched){clearGhosts();fullDamage=true;}
        for(auto i=ghosts.begin();i!=ghosts.end();){if(ghostProgress(*i,now)>=1.||(i->dust&&(!usingGL()||i->surface.visibility<=0.))){damageBox(i->drawnBox);freePicture(i->surface);i=ghosts.erase(i);}else {animating=true;++i;}}
        auto items=prepare(now,switched);
#ifdef LUVAREK_HAVE_GL
        if(gl){paintGL(items,now,retryFrame);return;}
#endif
        paintXRender(items,now,retryFrame);
        clearDamage();++frames;
        if(retryFrame)animating=true;
    }
#ifdef LUVAREK_HAVE_GL
    // The GL renderer redraws the whole screen (Orbit needs complete frames).
    void paintGL(std::vector<Item>& items,Clock::time_point now,bool& retryFrame){
        const bool frostWasReady=gl->frostReady();
        Pixmap wallpaper=rootPixmapOk?rootPixmap:0;
        if(opt.orbit&&opt.orbitDrag){
#ifdef LUVAREK_ORBIT_QT_WALLPAPER
            OrbitWallpaperImage image;
            if(readOrbitWallpaper(image,forceWallpaperReload)){
                gl->clearOrbitWallpaper();wallpaperFromFile=!image.rgba.empty()&&gl->orbitWallpaper(image.width,image.height,image.rgba.data());
            }
#endif
            forceWallpaperReload=false;
            if(!wallpaperFromFile&&rootPixmap!=orbitRootWallpaper){gl->clearOrbitWallpaper();orbitRootWallpaper=rootPixmap;}
        }
        if(wallpaper!=glRootPixmap)dropRootTexture();
        if(wallpaper&&wallpaper==badRootPixmap)wallpaper=0;
        // GL binds the pixmap itself: re-check it every frame, because setters may free the old
        // pixmap without changing _XROOTPMAP_ID (XRender keeps it alive through its Picture).
        if(wallpaper){Window rr;int x,y;unsigned int w,h,b,depth;if(!XGetGeometry(d,wallpaper,&rr,&x,&y,&w,&h,&b,&depth)||depth!=unsigned(rootDepth)){dropRootTexture();wallpaper=0;}}
        if(wallpaper){
            if(gl->draw(wallpaper,XVisualIDFromVisual(DefaultVisual(d,screen)),false,0,0,width,height,0,1.,rootPixW,rootPixH)==NativeGL::Draw::ok){
                glRootPixmap=wallpaper;
                if(opt.orbit&&opt.orbitDrag&&!wallpaperFromFile&&!gl->orbitWallpaperReady())gl->orbitWallpaper(width,height);
            }else{dropRootTexture();badRootPixmap=wallpaper;} // retried when _XROOTPMAP_ID changes
        }
        bool blockDrag=false;
        if(opt.orbit&&opt.orbitDrag)blockDrag=active&&has(active,stateAtom,fullAtom);
        for(auto& it:items){
            if(it.g){drawGhost(*it.g,now);continue;}
            auto& s=*it.s;
            if(drawSurface(s,s.visibility,true,luvarek_motion::pose(s.entranceStyle,s.visibility)))s.glRetries=0;else markSurfaceFailure(s,retryFrame);
            const bool entire=s.x<=0&&s.y<=0&&s.width>=width&&s.height>=height;
            if(entire&&s.overrideRedirect&&!(s.desktopType||s.dockType))blockDrag=true;
            // On desktops without a root pixmap or a readable wallpaper setting,
            // use the desktop window (which may include its icons), not another workspace.
            if(opt.orbit&&opt.orbitDrag&&!gl->orbitWallpaperReady()&&s.desktopType&&entire)gl->orbitWallpaper(width,height);
        }
        // Do not publish/capture a frame painted across a concurrent desktop change.
        if(opt.orbit&&first(root,currentDesktopAtom,XA_CARDINAL)!=desktop){animating=true;return;}
        if(opt.orbit){
            if(blockDrag&&!dragBlocked)gl->clearDrag();
            dragBlocked=blockDrag;
            bool transitioning=false;
            if(orbitStart!=Clock::time_point{}){
                double t=std::clamp(std::chrono::duration<double,std::milli>(Clock::now()-orbitStart).count()/opt.orbitDuration,0.,1.);
                if(t<1.)transitioning=gl->orbitFrame(width,height,t*t*(3.-2.*t),orbitDirection);
                if(!transitioning)orbitStart={};
            }
            if(transitioning)animating=true;else {gl->rememberOrbit(width,height);
                if(dragGrabbed&&!dragBlocked){auto n=desktopTotal;if(n>=2&&n<=12&&desktop<n)gl->rememberDrag(width,height,int(n),int(desktop));}
            }
        }
        if(gl->end()){
            clearDamage();++frames;glFailures=0;if(retryFrame||frostWasReady!=gl->frostReady())animating=true;
            if(glRestarts&&now-glRestoredAt>std::chrono::minutes(5))glRestarts=0;
            return;
        }
        if(++glFailures<maxFrameFailures){
            std::cerr<<"OpenGL frame failed ("<<glFailures<<"/"<<maxFrameFailures<<"); recreating textures\n";
            gl->forgetAll();glRootPixmap=0;animating=true;return;
        }
        std::cerr<<"OpenGL failed "<<glFailures<<" frames in a row; falling back to XRender\n";
        ungrabDrag();gl.reset();glRootPixmap=0;glFailures=0;scheduleGLRestart();fullDamage=true;paint();
    }
#endif
    // ---- events ---------------------------------------------------------------------
    void rootConfigured(int w,int h){
        if(w==width&&h==height)return;
        for(auto& [id,s]:surfaces){(void)id;s.spring.reset();}
        width=w;height=h;clearBuffer();fullDamage=true;updateRefresh();
    }
    bool handle(XEvent& e){ // returns true when something visible may have changed
        if(e.type==damageEvent+XDamageNotify){
            auto* de=reinterpret_cast<XDamageNotifyEvent*>(&e);auto o=damageOwner.find(de->damage);
            if(o==damageOwner.end()){XDamageSubtract(d,de->damage,None,None);return false;}
            auto& s=surfaces[o->second];
            if(!s.viewable||!s.picture||fullDamage){XDamageSubtract(d,de->damage,None,None);if(s.viewable)damageWindow(s);return s.viewable;}
            XserverRegion parts=XFixesCreateRegion(d,nullptr,0);XDamageSubtract(d,de->damage,None,parts);
            XFixesTranslateRegion(d,parts,s.gx+s.bw,s.gy+s.bw);XFixesUnionRegion(d,dirtyRegion,dirtyRegion,parts);XFixesDestroyRegion(d,parts);
            Box b=box(s.gx,s.gy,s.gw+2*s.bw,s.gh+2*s.bw);Box c{std::max(b.x1,0),std::max(b.y1,0),std::min(b.x2,width),std::min(b.y2,height)};dirtyBox.add(c);
            return true;
        }
        switch(e.type){
        case ClientMessage:
            if((opt.dust||opt.motion)&&e.xclient.message_type==closeEffectAtom&&e.xclient.format==32){
                auto it=surfaces.find(e.xclient.window);
                if(it!=surfaces.end()&&it->second.viewable&&it->second.managedFrame)it->second.closing=true;
            }
            return false;
        case CreateNotify: if(e.xcreatewindow.parent==root){addWindow(e.xcreatewindow.window,true);}return false;
        case DestroyNotify: if(e.xdestroywindow.event==root){forgetWindow(e.xdestroywindow.window,true);return true;}return false;
        case ReparentNotify:
            if(e.xreparent.event!=root)return false;
            if(e.xreparent.parent==root)addWindow(e.xreparent.window,true);else forgetWindow(e.xreparent.window,false,false); // managed by the WM: no closing fade
            return true;
        case MapNotify: if(e.xmap.event==root){auto it=surfaces.find(e.xmap.window);if(it==surfaces.end())addWindow(e.xmap.window,true);else if(!it->second.inputOnly)mapped(it->first,it->second);return true;}return false;
        case UnmapNotify: if(e.xunmap.event==root){auto it=surfaces.find(e.xunmap.window);if(it!=surfaces.end()&&it->second.viewable)retire(it->first,it->second);return true;}return false;
        case ConfigureNotify:{
            auto& c=e.xconfigure;
            if(c.window==root){rootConfigured(c.width,c.height);return true;}
            if(c.event!=root)return false;
            auto it=surfaces.find(c.window);if(it==surfaces.end())return false;auto& s=it->second;
            if(s.viewable)damageWindow(s);
#ifdef LUVAREK_HAVE_GL
            // No input grab or geometry changes: only the displayed mesh is deformed.
            if(opt.elastic&&gl&&gl->elasticReady()&&s.viewable&&elasticEligible(s)&&!unredirected&&!dragging&&orbitStart==Clock::time_point{}&&curDesktop==desktop&&s.gw==c.width&&s.gh==c.height&&s.bw==c.border_width)
                s.spring.moved(double(c.x)-s.gx,double(c.y)-s.gy,s.width,s.height,opt.elasticStrength,Clock::now());
            else s.spring.reset();
#endif
            s.gx=c.x;s.gy=c.y;s.gw=c.width;s.gh=c.height;s.bw=c.border_width;s.overrideRedirect=c.override_redirect;
            raise(c.window,c.above);
            if(s.viewable)damageWindow(s);
            return s.viewable;}
        case CirculateNotify:{
            if(e.xcirculate.event!=root)return false;
            auto w=e.xcirculate.window;auto it=surfaces.find(w);if(it==surfaces.end())return false;
            order.erase(std::remove(order.begin(),order.end(),w),order.end());
            if(e.xcirculate.place==PlaceOnTop)order.push_back(w);else order.insert(order.begin(),w);
            if(it->second.viewable){damageWindow(it->second);}return it->second.viewable;}
        case PropertyNotify:{
            auto& p=e.xproperty;
            if(p.window==root){
                if(p.atom==activeAtom){updateActive();return true;}
                if(p.atom==auraColorAtom){auraColor=first(root,auraColorAtom,XA_CARDINAL,0xa1c124)&0xffffffUL;return opt.aura&&usingGL();}
                if(p.atom==currentDesktopAtom){curDesktop=first(root,currentDesktopAtom,XA_CARDINAL);return true;}
                if(p.atom==desktopCountAtom){desktopTotal=first(root,desktopCountAtom,XA_CARDINAL);return false;}
                if(p.atom==rootPixmapAtom){updateRootPixmap();return true;}
                return false;
            }
            auto it=surfaces.find(p.window);if(it==surfaces.end()||it->second.inputOnly)return false;
            if(p.atom!=typeAtom&&p.atom!=opacityAtom&&p.atom!=squareAtom&&p.atom!=bareAtom&&p.atom!=noFrostAtom&&p.atom!=stateAtom)return false;
            readProperty(p.window,it->second,p.atom);if(it->second.viewable)damageWindow(it->second);return it->second.viewable;}
        case Expose: if(e.xexpose.window==overlay||e.xexpose.window==root){fullDamage=true;return true;}return false;
        default: break;
        }
#ifdef LUVAREK_HAVE_XRANDR
        if(randrEvent>=0&&e.type==randrEvent+RRScreenChangeNotify){XRRUpdateConfiguration(&e);updateRefresh();fullDamage=true;return true;}
#endif
        return false;
    }
public:
    explicit Engine(Options o):opt(o){}
    ~Engine(){if(!d)return;for(auto& [w,s]:surfaces){freePicture(s);if(s.damage)XDamageDestroy(d,s.damage);}clearGhosts();
#ifdef LUVAREK_HAVE_GL
        ungrabDrag();gl.reset();
#endif
        if(rootPicture){XRenderFreePicture(d,rootPicture);}if(dirtyRegion){XFixesDestroyRegion(d,dirtyRegion);}
        clearScratch();clearMasks();clearBuffer();if(black)XRenderFreePicture(d,black);if(output)XRenderFreePicture(d,output);if(redirected)XCompositeUnredirectSubwindows(d,root,CompositeRedirectManual);if(overlay)XCompositeReleaseOverlayWindow(d,root);if(owns&&XGetSelectionOwner(d,selection)==owner)XSetSelectionOwner(d,selection,None,CurrentTime);if(owner)XDestroyWindow(d,owner);XSync(d,False);XCloseDisplay(d);}
    int run(){
        d=XOpenDisplay(nullptr);if(!d){std::cerr<<"Cannot open X display\n";return 1;}XSetErrorHandler(luvarek_x::recordError);screen=DefaultScreen(d);root=RootWindow(d,screen);
        int event=0,error=0,major=0,minor=0;
        if(!XCompositeQueryExtension(d,&event,&error)||!XCompositeQueryVersion(d,&major,&minor)||(major==0&&minor<3)||!XDamageQueryExtension(d,&damageEvent,&error)||!XDamageQueryVersion(d,&major,&minor)||!XFixesQueryExtension(d,&event,&error)||!XFixesQueryVersion(d,&major,&minor)||major<2||!XRenderQueryExtension(d,&event,&error)){std::cerr<<"Required X11 composition extensions unavailable\n";return 1;}
        a8=XRenderFindStandardFormat(d,PictStandardA8);rootFormat=XRenderFindVisualFormat(d,DefaultVisual(d,screen));if(!a8||!rootFormat)return 1;
        selection=atom(("_NET_WM_CM_S"+std::to_string(screen)).c_str());owner=XCreateSimpleWindow(d,root,0,0,1,1,0,0,0);
        activeAtom=atom("_NET_ACTIVE_WINDOW");opacityAtom=atom("_NET_WM_WINDOW_OPACITY");typeAtom=atom("_NET_WM_WINDOW_TYPE");dockAtom=atom("_NET_WM_WINDOW_TYPE_DOCK");desktopAtom=atom("_NET_WM_WINDOW_TYPE_DESKTOP");menuAtom=atom("_NET_WM_WINDOW_TYPE_MENU");popupMenuAtom=atom("_NET_WM_WINDOW_TYPE_POPUP_MENU");dropdownMenuAtom=atom("_NET_WM_WINDOW_TYPE_DROPDOWN_MENU");tooltipAtom=atom("_NET_WM_WINDOW_TYPE_TOOLTIP");squareAtom=atom("_LUVAREK_SQUARE");bareAtom=atom("_LUVAREK_BARE");noFrostAtom=atom("_LUVAREK_NO_FROST");stateAtom=atom("_NET_WM_STATE");fullAtom=atom("_NET_WM_STATE_FULLSCREEN");rootPixmapAtom=atom("_XROOTPMAP_ID");currentDesktopAtom=atom("_NET_CURRENT_DESKTOP");desktopCountAtom=atom("_NET_NUMBER_OF_DESKTOPS");auraColorAtom=atom("_LUVAREK_AURA_COLOR");closeEffectAtom=atom("_LUVAREK_CLOSE_EFFECT");
        XGrabServer(d);if(XGetSelectionOwner(d,selection)!=None){XUngrabServer(d);std::cerr<<"Another compositor owns this display\n";return 2;}
        XSetSelectionOwner(d,selection,owner,CurrentTime);owns=XGetSelectionOwner(d,selection)==owner;if(!owns){XUngrabServer(d);return 2;}
        {luvarek_x::Trap trap(d);XCompositeRedirectSubwindows(d,root,CompositeRedirectManual);redirected=!trap.failed();}
        if(!redirected){XUngrabServer(d);return 1;}
        // Select structure events before reading the tree, both under the server grab: no window is missed.
        XSelectInput(d,root,SubstructureNotifyMask|StructureNotifyMask|PropertyChangeMask|ExposureMask);
        overlay=XCompositeGetOverlayWindow(d,root);if(!overlay){XUngrabServer(d);return 1;}
        XWindowAttributes ra{};if(!XGetWindowAttributes(d,root,&ra)){XUngrabServer(d);return 1;}width=ra.width;height=ra.height;rootDepth=ra.depth;
        {Window rr=0,parent=0,*children=nullptr;unsigned int count=0;if(XQueryTree(d,root,&rr,&parent,&children,&count)){for(unsigned i=0;i<count;++i)addWindow(children[i],true);if(children)XFree(children);}}
        XUngrabServer(d);
        dirtyRegion=XFixesCreateRegion(d,nullptr,0);
        XserverRegion empty=XFixesCreateRegion(d,nullptr,0);XFixesSetWindowShapeRegion(d,overlay,ShapeInput,0,0,empty);XFixesDestroyRegion(d,empty);
        XWindowAttributes oa{};if(!XGetWindowAttributes(d,overlay,&oa))return 1;auto* fmt=XRenderFindVisualFormat(d,oa.visual);if(!fmt)return 1;output=XRenderCreatePicture(d,overlay,fmt,0,nullptr);
        XRenderColor color{0,0,0,65535};black=XRenderCreateSolidFill(d,&color);
        XSelectInput(d,overlay,ExposureMask);
#ifdef LUVAREK_HAVE_XRANDR
        {int rrError=0;if(XRRQueryExtension(d,&randrEvent,&rrError))XRRSelectInput(d,root,RRScreenChangeNotifyMask);else randrEvent=-1;}
#endif
        updateRefresh();
        auraColor=first(root,auraColorAtom,XA_CARDINAL,0xa1c124)&0xffffffUL;updateActive();curDesktop=first(root,currentDesktopAtom,XA_CARDINAL);desktopTotal=first(root,desktopCountAtom,XA_CARDINAL);desktop=curDesktop;updateRootPixmap();
        XEvent announce{};announce.xclient.type=ClientMessage;announce.xclient.window=root;announce.xclient.message_type=atom("MANAGER");announce.xclient.format=32;announce.xclient.data.l[0]=CurrentTime;announce.xclient.data.l[1]=selection;announce.xclient.data.l[2]=owner;XSendEvent(d,root,False,StructureNotifyMask,&announce);
        if(opt.openGL){
#ifdef LUVAREK_HAVE_GL
            if(!startGL())std::cerr<<"OpenGL unavailable; falling back to XRender\n";
#else
            std::cerr<<"OpenGL not built; falling back to XRender\n";
#endif
        }
#ifdef LUVAREK_HAVE_GL
        installDrag();
#endif
        fullDamage=true;paint();
        std::cout<<"LUVAREK_COMPOSITOR_BACKEND "<<(usingGL()?"opengl":"xrender")<<'\n';
        running=true;XSync(d,False);std::cout<<"LUVAREK_COMPOSITOR_READY\n"<<std::flush;
        auto next=Clock::now();bool dirty=false;
        while(!quitting){while(XPending(d)){XEvent e;XNextEvent(d,&e);if(e.type==SelectionClear&&e.xselectionclear.selection==selection)return 2;
#ifdef LUVAREK_HAVE_GL
                if(dragEvent(e)){dirty=true;continue;}
                if(e.type==PropertyNotify&&e.xproperty.window==root&&e.xproperty.atom==rootPixmapAtom){badRootPixmap=0;dropRootTexture();}
                if(gl&&!wallpaperFromFile&&((e.type==PropertyNotify&&e.xproperty.window==root&&e.xproperty.atom==rootPixmapAtom)||(e.type==ConfigureNotify&&e.xconfigure.window==root))){
                    if(dragging)finishDrag(false,CurrentTime);
                    gl->clearOrbitWallpaper();
                }
                // New window maps or a workspace/layout change can invalidate the cached view.
                if(dragging&&(e.type==MapNotify||e.type==UnmapNotify||(e.type==ConfigureNotify&&e.xconfigure.window==root)||(e.type==PropertyNotify&&e.xproperty.window==root&&(e.xproperty.atom==currentDesktopAtom||e.xproperty.atom==desktopCountAtom||e.xproperty.atom==activeAtom)))){finishDrag(false,CurrentTime);dirty=true;}
#endif
                if(handle(e))dirty=true;
            }
            auto now=Clock::now();
#ifdef LUVAREK_HAVE_GL
            if(dragging&&now-dragActivity>std::chrono::seconds(20)){finishDrag(false,CurrentTime);dirty=true;}
            if(!gl&&glRetryAt!=Clock::time_point{}&&now>=glRetryAt){retryGL(now);dirty=true;}
#endif
            if(!checkUnredirect(now))return 1;
            const bool pendingUnredirect=candidateSince!=Clock::time_point{}&&!unredirected;
            if(unredirected){dirty=false;animating=false;}
            else if((dirty||animating)&&now>=next){paint();dirty=false;next=Clock::now()+frameInterval;}
            if(quitting)break;
            if(XPending(d))continue;
            int wait=250;
            if(!unredirected&&(dirty||animating))wait=std::max(1,int(std::chrono::duration_cast<std::chrono::milliseconds>(next-Clock::now()).count()));
            if(pendingUnredirect)wait=std::min(wait,50);
            pollfd fd{ConnectionNumber(d),POLLIN,0};int result=poll(&fd,1,wait);if(result<0&&errno!=EINTR)return 1;if(fd.revents&(POLLHUP|POLLERR|POLLNVAL))return 1;
        }
        std::cout<<"LUVAREK_COMPOSITOR_FRAMES "<<frames<<'\n'<<std::flush;
        return 0;
    }
    Atom atom(const char* s){return XInternAtom(d,s,False);}
};
}
int main(int argc,char** argv){Options o;try{for(int i=1;i<argc;++i){std::string a=argv[i];if(a=="--radius"&&i+1<argc)o.radius=std::clamp(std::stoi(argv[++i]),0,30);else if(a=="--opacity"&&i+1<argc){double v=std::stod(argv[++i]);if(!std::isfinite(v))return 64;o.opacity=std::clamp(v,.9,1.);}else if(a=="--backend"&&i+1<argc){std::string b=argv[++i];if(b!="xrender"&&b!="opengl")return 64;o.openGL=b=="opengl";}else if(a=="--dust")o.dust=true;else if(a=="--dust-style"&&i+1<argc){std::string v=argv[++i];if(v!="dust"&&v!="pixel"&&v!="gravity"&&v!="vortex")return 64;o.dustStyle=luvarek_dust::style(v);}else if(a=="--dust-duration"&&i+1<argc)o.dustDuration=std::clamp(std::stoi(argv[++i]),200,1000);else if(a=="--dust-count"&&i+1<argc)o.dustCount=std::clamp(std::stoi(argv[++i]),128,2048);else if(a=="--dust-size"&&i+1<argc)o.dustSize=std::clamp(std::stoi(argv[++i]),50,150);else if(a=="--dust-speed"&&i+1<argc)o.dustSpeed=std::clamp(std::stoi(argv[++i]),50,200);else if(a=="--frost")o.frost=true;else if(a=="--frost-radius"&&i+1<argc)o.frostRadius=std::clamp(std::stoi(argv[++i]),2,16);else if(a=="--frost-strength"&&i+1<argc)o.frostStrength=std::clamp(std::stoi(argv[++i]),10,100);else if(a=="--frost-shell-opacity"&&i+1<argc)o.frostShellOpacity=std::clamp(std::stoi(argv[++i]),70,100);else if(a=="--frost-opacity"&&i+1<argc)o.frostOpacity=std::clamp(std::stoi(argv[++i]),70,100);else if(a=="--aura")o.aura=true;else if(a=="--aura-strength"&&i+1<argc)o.auraStrength=std::clamp(std::stoi(argv[++i]),10,100);else if(a=="--elastic")o.elastic=true;else if(a=="--elastic-strength"&&i+1<argc)o.elasticStrength=std::clamp(std::stoi(argv[++i]),25,150);else if(a=="--no-shadow")o.shadow=false;else if(a=="--no-unredirect")o.unredirect=false;else if(a=="--animations")o.motion=true;else if((a=="--motion-open"||a=="--motion-close"||a=="--motion-minimize"||a=="--motion-restore")&&i+1<argc){std::string v=argv[++i];if(!luvarek_motion::valid(v))return 64;auto st=luvarek_motion::style(v);if(a=="--motion-open")o.openStyle=st;else if(a=="--motion-close")o.closeStyle=st;else if(a=="--motion-minimize")o.minStyle=st;else o.restoreStyle=st;}else if(a=="--orbit")o.orbit=true;else if(a=="--orbit-drag")o.orbitDrag=true;else if(a=="--orbit-sensitivity"&&i+1<argc)o.orbitSensitivity=std::clamp(std::stoi(argv[++i]),50,200);else if(a=="--orbit-duration"&&i+1<argc)o.orbitDuration=std::clamp(std::stoi(argv[++i]),150,700);else if(a=="--duration"&&i+1<argc)o.duration=std::clamp(std::stoi(argv[++i]),80,500);else if(a=="--help"){std::cout<<"luvarek-compositor [--backend xrender|opengl] [--radius 0..30] [--opacity 0.9..1] [--no-shadow] [--no-unredirect] [--animations] [--motion-open|--motion-close|--motion-minimize|--motion-restore fade|zoom|slide|fold|magic] [--duration 80..500] [--orbit] [--orbit-duration 150..700] [--orbit-drag] [--orbit-sensitivity 50..200] [--elastic] [--elastic-strength 25..150] [--frost] [--frost-radius 2..16] [--frost-strength 10..100] [--frost-opacity 70..100] [--frost-shell-opacity 70..100] [--aura] [--aura-strength 10..100] [--dust] [--dust-style dust|pixel|gravity|vortex] [--dust-duration 200..1000] [--dust-count 128..2048] [--dust-size 50..150] [--dust-speed 50..200]\n";return 0;}else return 64;}}catch(...){return 64;}std::signal(SIGTERM,stop);std::signal(SIGINT,stop);return Engine(o).run();}
