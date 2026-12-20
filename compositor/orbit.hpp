// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project workspace transition. No imported effect code.
#pragma once
#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <utility>

// Two GPU-side snapshots, with an explicit memory ceiling. No CPU readback.
// Geometry is a pair of adjacent cube faces, projected in homogeneous coordinates.
class NativeOrbit {
    GLuint previous=0, incoming=0;
    int width=0,height=0;
    bool valid=false, disabled=false; int failures=0, disabledW=0, disabledH=0;
    static void drain(){for(int i=0;i<32&&glGetError()!=GL_NO_ERROR;++i){}}
    // A single GL error must not switch the effect off for the whole session:
    // give up only after repeated consecutive failures at the same resolution.
    void fail(const char* what){
        reset();
        if(++failures>=3&&!disabled){disabled=true;std::cerr<<"Luvarek Orbit transition disabled: "<<what<<" failed repeatedly\n";}
    }
    void allocate(GLuint id){
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    }
    bool ensure(int w,int h){
        // A new resolution (monitor change) gets a fresh chance.
        if(disabled&&(w!=disabledW||h!=disabledH)){disabled=false;failures=0;}
        if(disabled)return false;
        if(w==width&&h==height&&previous&&incoming)return true;
        reset();
        if(w<=0||h<=0||uint64_t(w)*uint64_t(h)>8388608u)return false;
        GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
        if(w>limit||h>limit)return false;
        drain();width=w;height=h;glGenTextures(1,&previous);glGenTextures(1,&incoming);
        allocate(previous);allocate(incoming);
        if(!previous||!incoming||glGetError()!=GL_NO_ERROR){disabledW=w;disabledH=h;drain();fail("GPU snapshot allocation");return false;}
        return true;
    }
    void capture(GLuint id){
        glBindTexture(GL_TEXTURE_2D,id);glReadBuffer(GL_BACK);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,width,height);
    }
    static void face(GLuint id,double leftX,double leftZ,double rightX,double rightZ,double c,double s,double distance,float shade){
        glBindTexture(GL_TEXTURE_2D,id);glColor4f(shade,shade,shade,1);
        // The vertical coordinate is normalized to the viewport aspect ratio.
        auto v=[&](double x,double z,float y,float u,float texV){
            const double rx=c*x+s*z, rz=-s*x+c*z;
            glTexCoord2f(u,texV);glVertex4f(float(2*rx),2*y,0,float(distance-rz));
        };
        glBegin(GL_TRIANGLE_FAN);
        v(leftX,leftZ,1,0,1);v(leftX,leftZ,-1,0,0);
        v(rightX,rightZ,-1,1,0);v(rightX,rightZ,1,1,1);
        glEnd();
    }
public:
    void reset(){if(previous)glDeleteTextures(1,&previous);if(incoming)glDeleteTextures(1,&incoming);previous=incoming=0;width=height=0;valid=false;}
    bool ready(int w,int h)const{return valid&&width==w&&height==h;}
    void remember(int w,int h){
        if(!ensure(w,h))return;
        drain();capture(previous);valid=glGetError()==GL_NO_ERROR;
        if(valid)failures=0;else{disabledW=w;disabledH=h;drain();fail("GPU snapshot capture");}
    }
    bool paint(int w,int h,double progress,int direction){
        if(!ready(w,h))return false;
        drain();capture(incoming);
        if(glGetError()!=GL_NO_ERROR){disabledW=w;disabledH=h;drain();fail("GPU snapshot capture");return false;}
        const double t=std::clamp(progress,0.,1.);
        const double angle=t*1.5707963267948966, c=std::cos(angle), s=-direction*std::sin(angle);
        const double distance=3.+.65*std::sin(t*3.1415926535897932);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        glClearColor(.035f,.045f,.055f,1);glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_BLEND);glEnable(GL_TEXTURE_2D);
        if(distance*c>1.)face(previous,-1,1,1,1,c,s,distance,float(.72+.28*c));
        if(distance*std::sin(angle)>1.){
            if(direction>0)face(incoming,1,1,1,-1,c,s,distance,float(.72+.28*std::sin(angle)));
            else face(incoming,-1,-1,-1,1,c,s,distance,float(.72+.28*std::sin(angle)));
        }
        glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);glColor4f(1,1,1,1);
        return true;
    }
};
