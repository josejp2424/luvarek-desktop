// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: independent interactive workspace prism and bounded GPU cache.
#pragma once
#include <GL/gl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>

class OrbitDrag {
    static constexpr double pi=3.14159265358979323846;
    static constexpr uint64_t budget=64ull*1024*1024;
    struct Snapshot { GLuint texture=0; uint64_t stamp=0; };
    std::array<Snapshot,12> snapshots{};
    int width=0,height=0,count=0; uint64_t tick=0;
    GLuint wallpaper=0;
    bool unavailable=false; int failures=0, failedW=0, failedH=0;
    static void drain(){for(int i=0;i<32&&glGetError()!=GL_NO_ERROR;++i){}}
    void drop(Snapshot& s){if(s.texture)glDeleteTextures(1,&s.texture);s={};}
    static int wrap(int i,int n){return (i%n+n)%n;}
    static int faces(int n){return n==2?4:n;}
public:
    void clearSnapshots(){for(auto& s:snapshots)drop(s);width=height=count=0;tick=0;}
    void clearWallpaper(){if(wallpaper)glDeleteTextures(1,&wallpaper);wallpaper=0;clearSnapshots();}
    void reset(){clearWallpaper();}
    bool hasWallpaper()const{return wallpaper!=0;}
    bool setWallpaper(int w,int h,const unsigned char* rgba=nullptr){
        if(w<=0||h<=0||uint64_t(w)*h*4>32ull*1024*1024)return false;
        GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);if(w>limit||h>limit)return false;
        clearWallpaper();drain();glGenTextures(1,&wallpaper);glBindTexture(GL_TEXTURE_2D,wallpaper);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        if(!rgba){glReadBuffer(GL_BACK);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);}
        if(!wallpaper||glGetError()!=GL_NO_ERROR){clearWallpaper();drain();return false;}
        return true;
    }
    bool remember(int w,int h,int n,int desktop){
        // A resolution change gives the cube a fresh chance after repeated failures.
        if(unavailable&&(w!=failedW||h!=failedH)){unavailable=false;failures=0;}
        if(unavailable||n<2||n>12||desktop<0||desktop>=n||w<=0||h<=0)return false;
        if(w!=width||h!=height||n!=count){clearSnapshots();width=w;height=h;count=n;}
        uint64_t bytes=uint64_t(w)*h*4;
        if(bytes>budget)return false;
        GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);if(w>limit||h>limit)return false;
        auto& s=snapshots[desktop];drain();
        if(!s.texture){
            unsigned used=0;for(auto& p:snapshots)if(p.texture)++used;
            while((used+1)*bytes>budget){auto* oldest=&snapshots[0];for(auto& p:snapshots)if(p.texture&&(!oldest->texture||p.stamp<oldest->stamp))oldest=&p;drop(*oldest);--used;}
            glGenTextures(1,&s.texture);glBindTexture(GL_TEXTURE_2D,s.texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        }
        glBindTexture(GL_TEXTURE_2D,s.texture);glReadBuffer(GL_BACK);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        if(!s.texture||glGetError()!=GL_NO_ERROR){
            drain();clearSnapshots();failedW=w;failedH=h;
            // One bad capture is not a reason to switch the cube off for the session.
            if(++failures>=3){unavailable=true;std::cerr<<"Luvarek interactive Orbit disabled: GPU snapshot failed repeatedly\n";}
            return false;
        }
        failures=0;s.stamp=++tick;return true;
    }
    bool ready(int w,int h,int n,int desktop)const{return !unavailable&&w==width&&h==height&&n==count&&desktop>=0&&desktop<n&&snapshots[desktop].texture;}
    static int target(int start,int n,double steps){return wrap(start+int(std::lround(steps)),n);}
    bool paint(int w,int h,int n,int start,double steps,double tilt){
        if(!ready(w,h,n,start))return false;
        const int sides=faces(n);const double step=2*pi/sides, radius=1/std::tan(pi/sides);
        const double rotation=steps*step, dist=radius+2.8, ct=std::cos(tilt),st=std::sin(tilt);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        glClearColor(.045f,.065f,.075f,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_BLEND);
        auto vertex=[&](double x,double y,double z){const double yy=ct*y-st*z,zz=st*y+ct*z;glVertex4f(float(2.35*x),float(2.35*yy),0,float(dist-zz));};
        // With the camera outside a convex prism, visible faces do not overlap.
        for(int k=0;k<sides;++k){
            // Two desktops repeat on alternating sides; other counts use one face each.
            const double a=k*step-rotation, c=std::cos(a),s=std::sin(a);
            if(dist*ct*c<=radius)continue;
            const int desk=wrap(start+k,n);const auto tex=snapshots[desk].texture?snapshots[desk].texture:wallpaper;
            auto v=[&](double x,double y){vertex(radius*s+x*c,y,radius*c-x*s);};
            const float shade=float(.60+.40*std::max(0.,ct*c));
            if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);glColor4f(shade,shade,shade,1);}
            else{glDisable(GL_TEXTURE_2D);glColor4f(.13f*shade,.23f*shade,.25f*shade,1);}
            glBegin(GL_TRIANGLE_FAN);glTexCoord2f(0,1);v(-1,1);glTexCoord2f(0,0);v(-1,-1);glTexCoord2f(1,0);v(1,-1);glTexCoord2f(1,1);v(1,1);glEnd();
            glDisable(GL_TEXTURE_2D);
        }
        // Both caps use the wallpaper. The upper cap carries the existing LUVAREK
        // menu logo (resources/luvarek-menu.svg), drawn as planar geometry.
        if(std::abs(dist*st)>1.){
            const double y=st>0?1.:-1.,r=radius/std::cos(pi/sides);
            const double c=std::cos(rotation),s=std::sin(rotation);
            auto cap=[&](double x,double z){vertex(c*x-s*z,y,s*x+c*z);};
            if(wallpaper){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,wallpaper);glColor4f(.75f,.75f,.75f,1);}
            else{glDisable(GL_TEXTURE_2D);glColor4f(.10f,.17f,.19f,1);}
            glBegin(GL_TRIANGLE_FAN);
            for(int k=0;k<sides;++k){double a=(k+.5)*step;double x=r*std::sin(a),z=r*std::cos(a);glTexCoord2f(float(.5+x/(2*r)),float(.5+z/(2*r)));cap(x,z);}
            glEnd();glDisable(GL_TEXTURE_2D);
            if(y>0){
                // SVG coordinates, centered within the cap, with the same brand green.
                auto point=[&](double x,double z){cap((x-57.5)*radius*.015,(49.5-z)*radius*.015);};
                auto quad=[&](double a,double b,double c1,double d,double e,double f,double g,double h1){glBegin(GL_TRIANGLE_FAN);point(a,b);point(c1,d);point(e,f);point(g,h1);glEnd();};
                glColor4f(0.6314f,0.7569f,0.1412f,1);
                quad(16,15,33,15,33,84,16,84);quad(33,67,79,67,79,84,33,84);
                quad(39,15,57,15,72,67,60,67);quad(70,43,83,15,99,15,72,67);
            }
        }
        glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);glColor4f(1,1,1,1);return true;
    }
};
