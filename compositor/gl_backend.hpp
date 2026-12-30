// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project OpenGL renderer; no external compositor code.
#pragma once
#include <X11/Xlib.h>
#include <GL/gl.h>
#include <GL/glx.h>
#include <GL/glxext.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shapeconst.h>
#include "native_shader.hpp"
#include "frost.hpp"
#include "elastic.hpp"
#include "dust.hpp"
#include "xerror_trap.hpp"
#include "orbit.hpp"
#include "orbit_drag.hpp"

class NativeGL {
    Display* d; int screen; Window child=0; Colormap colormap=0;
    GLXWindow drawable=0; GLXContext context=nullptr;
    GLXFBConfig* configs=nullptr; int count=0; int width=0,height=0;
    using Bind=void (*)(Display*,GLXDrawable,int,const int*);
    using Release=void (*)(Display*,GLXDrawable,int);
    Bind bind=nullptr; Release release=nullptr;
    bool failed=false;
    std::vector<Pixmap> bound; // texture-from-pixmap bindings held until the frame is finished
    NativeShader shader; FrostShader frost; NativeOrbit orbit; OrbitDrag drag;
    struct Texture {GLXPixmap image=0; GLuint name=0; bool inverted=false; bool bound=false;};
    std::unordered_map<Pixmap,Texture> textures;
    int attr(GLXFBConfig f,int key){int v=0;glXGetFBConfigAttrib(d,f,key,&v);return v;}
    struct Point{float x,y;};
    static std::vector<Point> outline(float x,float y,float w,float h,float r){
        r=std::clamp(r,0.f,std::min(w,h)*.5f);
        std::vector<Point> points;points.reserve(36);
        const float cx[]={x+w-r,x+w-r,x+r,x+r},cy[]={y+r,y+h-r,y+h-r,y+r};
        for(int i=0;i<4;++i)for(int j=0;j<=8;++j){float a=(-90.f+i*90.f+j*90.f/8.f)*0.01745329252f;points.push_back({cx[i]+r*std::cos(a),cy[i]+r*std::sin(a)});}
        return points;
    }
    void drop(Texture& t){if(t.bound&&t.image){glFinish();release(d,t.image,GLX_FRONT_LEFT_EXT);t.bound=false;}if(t.name)glDeleteTextures(1,&t.name);if(t.image)glXDestroyPixmap(d,t.image);t={};}
    static void drainErrors(){for(int i=0;i<32&&glGetError()!=GL_NO_ERROR;++i){}}
    // unsupported=true means no GLX config can ever texture this visual (a capability
    // problem); otherwise the failure is transient (pixmap vanished, resized, ...).
    Texture* texture(Pixmap pix,VisualID visual,bool alpha,bool& unsupported){
        unsupported=false;
        if(auto it=textures.find(pix);it!=textures.end())return &it->second;
        GLXFBConfig cfg=nullptr;
        for(int i=0;i<count;++i){auto f=configs[i];if(unsigned(attr(f,GLX_VISUAL_ID))!=visual||!(attr(f,GLX_DRAWABLE_TYPE)&GLX_PIXMAP_BIT)||!(attr(f,GLX_BIND_TO_TEXTURE_TARGETS_EXT)&GLX_TEXTURE_2D_BIT_EXT)||!attr(f,alpha?GLX_BIND_TO_TEXTURE_RGBA_EXT:GLX_BIND_TO_TEXTURE_RGB_EXT))continue;cfg=f;break;}
        if(!cfg){unsupported=true;return nullptr;}
        int args[]={GLX_TEXTURE_TARGET_EXT,GLX_TEXTURE_2D_EXT,GLX_TEXTURE_FORMAT_EXT,alpha?GLX_TEXTURE_FORMAT_RGBA_EXT:GLX_TEXTURE_FORMAT_RGB_EXT,None};
        luvarek_x::Trap trap(d);Texture t;t.image=glXCreatePixmap(d,cfg,pix,args);
        if(trap.failed()||!t.image){if(t.image){glXDestroyPixmap(d,t.image);XSync(d,False);}return nullptr;}
        t.inverted=attr(cfg,GLX_Y_INVERTED_EXT)!=0;glGenTextures(1,&t.name);glBindTexture(GL_TEXTURE_2D,t.name);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        if(!t.name||glGetError()!=GL_NO_ERROR){drop(t);drainErrors();return nullptr;}
        return &textures.emplace(pix,t).first->second;
    }
public:
    enum class Draw { ok, transient, unsupported };
    NativeGL(Display* display,int s):d(display),screen(s){}
    NativeGL(const NativeGL&)=delete;NativeGL& operator=(const NativeGL&)=delete;
    ~NativeGL(){if(context){if(drawable&&glXMakeContextCurrent(d,drawable,drawable,context)){drag.reset();orbit.reset();frost.reset();shader.reset();for(auto& [p,t]:textures){(void)p;drop(t);}textures.clear();glXMakeContextCurrent(d,None,None,nullptr);}glXDestroyContext(d,context);}if(drawable)glXDestroyWindow(d,drawable);if(child)XDestroyWindow(d,child);if(colormap)XFreeColormap(d,colormap);if(configs)XFree(configs);XSync(d,False);}
    bool init(Window overlay,int w,int h,bool enableFrost=false){
        int major=0,minor=0;if(!glXQueryVersion(d,&major,&minor)||(major==1&&minor<3))return false;
        const char* ext=glXQueryExtensionsString(d,screen);if(!ext||std::string(" ").append(ext).append(" ").find(" GLX_EXT_texture_from_pixmap ")==std::string::npos)return false;
        bind=reinterpret_cast<Bind>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXBindTexImageEXT")));release=reinterpret_cast<Release>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXReleaseTexImageEXT")));if(!bind||!release)return false;
        configs=glXGetFBConfigs(d,screen,&count);if(!configs)return false;
        GLXFBConfig target=nullptr;XVisualInfo* vi=nullptr;
        for(int i=0;i<count;++i){auto f=configs[i];if(!(attr(f,GLX_DRAWABLE_TYPE)&GLX_WINDOW_BIT)||!(attr(f,GLX_RENDER_TYPE)&GLX_RGBA_BIT)||!attr(f,GLX_DOUBLEBUFFER)||attr(f,GLX_RED_SIZE)<8||attr(f,GLX_GREEN_SIZE)<8||attr(f,GLX_BLUE_SIZE)<8||attr(f,GLX_ALPHA_SIZE)!=0)continue;vi=glXGetVisualFromFBConfig(d,f);if(vi&&vi->depth==DefaultDepth(d,screen)){target=f;break;}if(vi)XFree(vi);vi=nullptr;}
        if(!target)return false;
        luvarek_x::Trap trap(d);colormap=XCreateColormap(d,RootWindow(d,screen),vi->visual,AllocNone);
        XSetWindowAttributes a{};a.colormap=colormap;a.border_pixel=0;a.background_pixel=0;a.override_redirect=True;a.event_mask=ExposureMask;
        child=XCreateWindow(d,overlay,0,0,w,h,0,vi->depth,InputOutput,vi->visual,CWColormap|CWBorderPixel|CWBackPixel|CWOverrideRedirect|CWEventMask,&a);XFree(vi);
        XserverRegion empty=XFixesCreateRegion(d,nullptr,0);XFixesSetWindowShapeRegion(d,child,ShapeInput,0,0,empty);XFixesDestroyRegion(d,empty);
        drawable=glXCreateWindow(d,target,child,nullptr);context=glXCreateNewContext(d,target,GLX_RGBA_TYPE,nullptr,True);
        if(trap.failed()||!drawable||!context||!glXMakeContextCurrent(d,drawable,drawable,context))return false;
        if(!glXIsDirect(d,context))return false;
        auto* renderer=glGetString(GL_RENDERER);if(!renderer)return false;
        // Compatibility context is intentionally used for the first native GL renderer.
        glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        if(glGetError()!=GL_NO_ERROR)return false;
        const bool shaderReady=shader.init();
        if(enableFrost&&shaderReady)frost.init();
        std::cout<<"LUVAREK_GL_PIPELINE "<<(shaderReady?"glsl":"fixed")<<'\n';
        XMapWindow(d,child);if(trap.failed())return false;
        width=w;height=h;std::cout<<"LUVAREK_GL_RENDERER "<<renderer<<'\n';return true;
    }
    void forget(Pixmap p){auto it=textures.find(p);if(it!=textures.end()){drop(it->second);textures.erase(it);}bound.erase(std::remove(bound.begin(),bound.end(),p),bound.end());}
    // Drop every window texture (not the Orbit snapshots); used to recover from a bad frame.
    void forgetAll(){releaseBound();for(auto& [p,t]:textures){(void)p;drop(t);}textures.clear();drainErrors();}
    void releaseBound(){
        if(bound.empty())return;
        glFinish(); // one pipeline flush per frame instead of one per window
        for(auto p:bound){auto it=textures.find(p);if(it!=textures.end()&&it->second.bound){release(d,it->second.image,GLX_FRONT_LEFT_EXT);it->second.bound=false;}}
        bound.clear();
    }
    void begin(int w,int h){
        releaseBound();drainErrors();failed=false;if(w!=width||h!=height){XResizeWindow(d,child,w,h);XSync(d,False);width=w;height=h;}
        glViewport(0,0,w,h);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,w,h,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();glClearColor(21.f/255,25.f/255,28.f/255,1);glClear(GL_COLOR_BUFFER_BIT);
    }
    bool elasticReady()const{return shader.ready();}
    bool frostReady()const{return frost.ready();}
    // Subdivide only actively deformed windows. UVs and shadow share the same
    // undeformed coordinate space; no extra textures or framebuffer allocations.
    template<class Vertex> static void mesh(float x,float y,float w,float h,int pad,Vertex vertex){
        constexpr int nx=16,ny=12;
        auto coord=[](int i,int n,float size,int p){
            if(!p)return size*i/n;
            if(i==0)return -float(p);
            if(i==n+2)return size+p;
            return size*(i-1)/n;
        };
        const int cols=nx+(pad?2:0),rows=ny+(pad?2:0);
        for(int j=0;j<rows;++j){glBegin(GL_TRIANGLE_STRIP);
            for(int i=0;i<=cols;++i){const float px=x+coord(i,nx,w,pad);vertex(px,y+coord(j,ny,h,pad));vertex(px,y+coord(j+1,ny,h,pad));}
            glEnd();}
    }
    void shadow(int x,int y,int w,int h,int radius,double opacity,ElasticSpring::Offset bend={},luvarek_motion::Pose motion={}){
        glDisable(GL_TEXTURE_2D);
        if(shader.ready()){
            shader.begin(x,y,w,h,radius,float(opacity),true,bend.x,bend.y,motion);
            if(bend.active()||motion.active())mesh(x,y,w,h,12,[](float px,float py){glVertex2f(px,py);});
            else {glBegin(GL_TRIANGLE_FAN);glVertex2f(x-12,y-12);glVertex2f(x+w+12,y-12);glVertex2f(x+w+12,y+h+12);glVertex2f(x-12,y+h+12);glEnd();}
            shader.end();return;
        }
        // Original smooth, non-overlapping shadow rings with an outward alpha falloff.
        for(int spread=12;spread>0;--spread){auto outer=outline(x-spread,y-spread,w+2*spread,h+2*spread,radius+spread);int k=spread-1;auto inner=outline(x-k,y-k,w+2*k,h+2*k,radius+k);
            auto alpha=[&](int dist){float t=(12-dist)/12.f;return float(opacity)*.23f*t*t;};glBegin(GL_QUAD_STRIP);
            for(size_t i=0;i<=outer.size();++i){auto a=outer[i%outer.size()],b=inner[i%inner.size()];glColor4f(0,0,0,alpha(spread));glVertex2f(a.x,a.y);glColor4f(0,0,0,alpha(k));glVertex2f(b.x,b.y);}glEnd();}
    }
    // Draw after the shadow and before the window, preserving normal stacking.
    void aura(int x,int y,int w,int h,int radius,double opacity,unsigned color,ElasticSpring::Offset bend={},luvarek_motion::Pose motion={}){
        if(!shader.ready()||opacity<=0.)return;
        constexpr int pad=24;
        glDisable(GL_TEXTURE_2D);
        shader.beginAura(x,y,w,h,radius,float(opacity),color,bend.x,bend.y,motion);
        if(bend.active()||motion.active())mesh(x,y,w,h,pad,[](float px,float py){glVertex2f(px,py);});
        else {glBegin(GL_TRIANGLE_FAN);glVertex2f(x-pad,y-pad);glVertex2f(x+w+pad,y-pad);glVertex2f(x+w+pad,y+h+pad);glVertex2f(x-pad,y+h+pad);glEnd();}
        shader.end();
    }
    // A failure here concerns one surface only: the caller decides what to do with it.
    Draw draw(Pixmap pix,VisualID visual,bool alpha,int x,int y,int w,int h,int radius,double opacity,int repeatW=0,int repeatH=0,ElasticSpring::Offset bend={},int frostRadius=0,int frostStrength=0,luvarek_motion::Pose motion={}){
        if(failed)return Draw::transient;
        bool unsupported=false;auto* t=texture(pix,visual,alpha,unsupported);
        if(!t){if(unsupported)std::cerr<<"Luvarek GL: visual 0x"<<std::hex<<visual<<std::dec<<" has no texture-from-pixmap config\n";return unsupported?Draw::unsupported:Draw::transient;}
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,t->name);
        if(!t->bound){
            drainErrors();luvarek_x::Trap trap(d);
            glXWaitX();bind(d,t->image,GLX_FRONT_LEFT_EXT,nullptr);
            if(trap.failed()||glGetError()!=GL_NO_ERROR){glDisable(GL_TEXTURE_2D);forget(pix);drainErrors();return Draw::transient;}
            t->bound=true;bound.push_back(pix);
        }
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,repeatW?GL_REPEAT:GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,repeatH?GL_REPEAT:GL_CLAMP_TO_EDGE);
        float o=float(opacity);glColor4f(o,o,o,o);
        auto vertex=[&](float px,float py){float u=(px-x)/(repeatW?repeatW:w),v=(py-y)/(repeatH?repeatH:h);glTexCoord2f(u,t->inverted?v:1-v);glVertex2f(px,py);};
        if(frostRadius>0&&frostStrength>0&&(alpha||opacity<.999)&&frost.begin(x,y,w,h,width,height,radius,o,alpha,frostRadius,frostStrength,bend.x,bend.y)){
            if(bend.active())mesh(x,y,w,h,0,vertex);
            else {glBegin(GL_TRIANGLE_FAN);vertex(x,y);vertex(x+w,y);vertex(x+w,y+h);vertex(x,y+h);glEnd();}
            frost.end();
        }else if(shader.ready()){
            shader.begin(x,y,w,h,radius,o,false,bend.x,bend.y,motion);
            if(bend.active()||motion.active())mesh(x,y,w,h,0,vertex);
            else {glBegin(GL_TRIANGLE_FAN);vertex(x,y);vertex(x+w,y);vertex(x+w,y+h);vertex(x,y+h);glEnd();}
            shader.end();
        }else{
            auto points=outline(x,y,w,h,float(radius));glBegin(GL_TRIANGLE_FAN);vertex(x+w*.5f,y+h*.5f);for(auto p:points)vertex(p.x,p.y);vertex(points.front().x,points.front().y);glEnd();
        }
        // The binding is released once per frame in releaseBound(), after a single glFinish().
        glDisable(GL_TEXTURE_2D);return Draw::ok;
    }
    // Continues a window frame's 2 px edge around the two rounded bottom corners.
    // The colour is the frame's own left edge, so it follows the theme and focus.
    void frameCorners(Pixmap pix,VisualID visual,bool alpha,int x,int y,int w,int h,int radius,double opacity){
        if(failed||radius<2||w<2*radius||h<2*radius)return;
        bool unsupported=false;auto* t=texture(pix,visual,alpha,unsupported);
        if(!t||!t->bound)return;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,t->name);
        const float o=float(opacity);glColor4f(o,o,o,o);
        glTexCoord2f(.5f/w,.5f); // one texel of the side edge, half way down
        const float cy=float(y+h-radius),outer=float(radius),inner=outer-2.f;
        for(int side=0;side<2;++side){
            const float cx=float(side?x+w-radius:x+radius),dir=side?1.f:-1.f;
            glBegin(GL_QUAD_STRIP);
            for(int i=0;i<=16;++i){
                const float a=float(i)*1.5707963f/16.f,c=std::cos(a)*dir,s=std::sin(a);
                glVertex2f(cx+c*outer,cy+s*outer);glVertex2f(cx+c*inner,cy+s*inner);
            }
            glEnd();
        }
        glDisable(GL_TEXTURE_2D);
    }
    // A single textured batch; original UVs keep rounded clipping and alpha intact.
    bool dust(Pixmap pix,VisualID visual,bool alpha,int x,int y,int w,int h,int radius,double opacity,
              int count,int size,int speed,luvarek_dust::Style style,double progress){
        if(!shader.ready()||failed)return false;
        bool unsupported=false;auto* t=texture(pix,visual,alpha,unsupported);if(!t)return false;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,t->name);
        if(!t->bound){
            drainErrors();luvarek_x::Trap trap(d);glXWaitX();bind(d,t->image,GLX_FRONT_LEFT_EXT,nullptr);
            if(trap.failed()||glGetError()!=GL_NO_ERROR){glDisable(GL_TEXTURE_2D);forget(pix);drainErrors();return false;}
            t->bound=true;bound.push_back(pix);
        }
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        shader.beginDust(w,h,radius,float(opacity),t->inverted);
        glBegin(GL_QUADS);
        luvarek_dust::particles(w,h,count,size,speed,style,progress,[&](const luvarek_dust::Particle& p){
            const float cs=std::cos(p.angle),sn=std::sin(p.angle);
            glColor4f(1,1,1,p.alpha);
            auto vertex=[&](float u,float v){
                const float a=(u-.5f)*p.w*p.scale,b=(v-.5f)*p.h*p.scale;
                const float tx=(p.x+u*p.w)/w,ty=(p.y+v*p.h)/h;
                glTexCoord2f(tx,t->inverted?ty:1-ty);
                glVertex2f(x+p.x+p.w*.5f+p.dx+a*cs-b*sn,y+p.y+p.h*.5f+p.dy+a*sn+b*cs);
            };
            vertex(0,0);vertex(1,0);vertex(1,1);vertex(0,1);
        });
        glEnd();shader.end();glColor4f(1,1,1,1);glDisable(GL_TEXTURE_2D);return true;
    }
    bool orbitReady(int w,int h)const{return orbit.ready(w,h);}
    bool orbitFrame(int w,int h,double t,int direction){return !failed&&orbit.paint(w,h,t,direction);}
    void rememberOrbit(int w,int h){if(!failed)orbit.remember(w,h);}
    bool dragReady(int w,int h,int n,int desk)const{return drag.ready(w,h,n,desk);}
    void rememberDrag(int w,int h,int n,int desk){if(!failed)drag.remember(w,h,n,desk);}
    void clearDrag(){drag.clearSnapshots();}
    void clearOrbitWallpaper(){drag.clearWallpaper();}
    bool orbitWallpaperReady()const{return drag.hasWallpaper();}
    bool orbitWallpaper(int w,int h,const unsigned char* data=nullptr){return !failed&&drag.setWallpaper(w,h,data);}
    bool dragFrame(int w,int h,int n,int desk,double steps,double tilt){return !failed&&drag.paint(w,h,n,desk,steps,tilt);}
    // Only GL state and the swap itself decide whether the frame failed; X errors
    // caused by clients (closed windows, freed root pixmaps) are not GL failures.
    bool end(){
        const bool clean=!failed&&glGetError()==GL_NO_ERROR;
        releaseBound();luvarek_x::Trap trap(d);glXSwapBuffers(d,drawable);
        const bool swapped=!trap.failed();
        const bool ok=clean&&swapped&&glGetError()==GL_NO_ERROR;drainErrors();return ok;
    }
    void markFailed(){failed=true;}
    bool frameFailed()const{return failed;}
    Window window()const{return child;}
};
