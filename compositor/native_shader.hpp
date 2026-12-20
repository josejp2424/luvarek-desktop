// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project shader implementation, written for Luvarek.
#pragma once
#include <GL/gl.h>
#include <GL/glx.h>
#include <iostream>
#include <cstdlib>
#include "motion_fx.hpp"

// A compatibility-context GLSL 1.20 program. Resolve entry points at runtime
// so an older GL implementation can retain the original polygon renderer.
class NativeShader {
    GLuint program=0;
    using CreateShader=GLuint(*)(GLenum);
    using ShaderSource=void(*)(GLuint,GLsizei,const char* const*,const GLint*);
    using ObjectAction=void(*)(GLuint);
    using ObjectStatus=void(*)(GLuint,GLenum,GLint*);
    using ObjectLog=void(*)(GLuint,GLsizei,GLsizei*,char*);
    using CreateProgram=GLuint(*)();
    using Attach=void(*)(GLuint,GLuint);
    using Location=GLint(*)(GLuint,const char*);
    using Uniform1i=void(*)(GLint,GLint);
    using Uniform1f=void(*)(GLint,GLfloat);
    using Uniform2f=void(*)(GLint,GLfloat,GLfloat);
    using Uniform3f=void(*)(GLint,GLfloat,GLfloat,GLfloat);
    CreateShader createShader=nullptr;ShaderSource source=nullptr;
    ObjectAction compile=nullptr,deleteShader=nullptr,link=nullptr,deleteProgram=nullptr,use=nullptr;
    ObjectStatus shaderStatus=nullptr,programStatus=nullptr;
    ObjectLog shaderLog=nullptr,programLog=nullptr;
    CreateProgram createProgram=nullptr;Attach attach=nullptr;Location location=nullptr;
    Uniform1i uniform1i=nullptr;Uniform1f uniform1f=nullptr;Uniform2f uniform2f=nullptr;Uniform3f uniform3f=nullptr;
    GLint origin=-1,extent=-1,radius=-1,opacity=-1,mode=-1,sampler=-1,bend=-1,auraColor=-1,dustFlip=-1,motionMode=-1,motionAmount=-1;
    template<class T> static bool load(T& p,const char* name){p=reinterpret_cast<T>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name)));return p!=nullptr;}
    static constexpr const char* vertex=R"GLSL(#version 120
uniform vec2 origin;
uniform vec2 extent;
uniform vec2 bend;
uniform int mode;
uniform float dustFlip;
uniform int motionMode;
uniform float motionAmount;
varying float particleAlpha;
varying vec2 local;
varying vec2 uv;
void main() {
    local=gl_Vertex.xy-origin;
    uv=gl_MultiTexCoord0.xy;
    particleAlpha=gl_Color.a;
    if(mode==3) local=vec2(uv.x,mix(uv.y,1.0-uv.y,dustFlip))*extent;
    // Keep source coordinates intact; deform only the projected mesh.
    vec2 q=clamp(local/extent,vec2(0.0),vec2(1.0));
    float edge=2.0*abs(q.x-0.5);
    float weight=0.12+0.68*q.y*q.y+0.20*edge*edge;
    vec4 pos=gl_Vertex;
    pos.xy+=bend*weight;
    float a=motionAmount;
    if(motionMode==1) { // centered zoom
        pos.xy=origin+extent*0.5+(pos.xy-origin-extent*0.5)*(1.0-0.65*a);
    } else if(motionMode==2) { // downward slide
        pos.y+=min(extent.y*0.6,180.0)*a;
    } else if(motionMode==3) { // four alternating folds, compressed toward center
        float ridge=abs(fract(q.y*4.0)-0.5)*2.0;
        pos.x=origin.x+extent.x*0.5+(pos.x-origin.x-extent.x*0.5)*(1.0-0.42*a*ridge);
        pos.y=origin.y+extent.y*0.5+(pos.y-origin.y-extent.y*0.5)*(1.0-0.85*a);
    } else if(motionMode==4) { // taper and curve toward lower edge (lamp)
        float funnel=1.0-0.92*a*(0.25+0.75*q.y);
        pos.x=origin.x+extent.x*0.5+(pos.x-origin.x-extent.x*0.5)*funnel;
        pos.y=origin.y+extent.y-(origin.y+extent.y-pos.y)*(1.0-0.9*a);
        pos.y+=min(extent.y*0.3,100.0)*a*q.y;
    }
    gl_Position=gl_ModelViewProjectionMatrix*pos;
}
)GLSL";
    static constexpr const char* fragment=R"GLSL(#version 120
uniform sampler2D image;
uniform vec2 extent;
uniform float radius;
uniform float opacity;
uniform int mode;
uniform vec3 auraColor;
varying float particleAlpha;
varying vec2 local;
varying vec2 uv;
// Signed distance to a rounded rectangle, negative on the inside.
float edgeDistance() {
    vec2 halfSize=extent*0.5;
    float r=clamp(radius,0.0,min(halfSize.x,halfSize.y));
    vec2 q=abs(local-halfSize)-(halfSize-vec2(r));
    return length(max(q,vec2(0.0)))+min(max(q.x,q.y),0.0)-r;
}
void main() {
    float d=edgeDistance();
    if(mode==1) {
        // Analytic shadow falloff outside the window, no darkening inside it.
        float t=clamp(1.0-d/12.0,0.0,1.0);
        float a=opacity*0.23*t*t*step(0.0,d);
        gl_FragColor=vec4(0.0,0.0,0.0,a);
    } else if(mode==2) {
        // Aura: compact, smooth outer halo, no illumination inside the window.
        float falloff=1.0-smoothstep(0.0,24.0,d);
        float edge=smoothstep(-0.75,0.75,d);
        float a=opacity*0.72*falloff*falloff*edge;
        gl_FragColor=vec4(auraColor*a,a);
    } else {
        float coverage=radius>0.0?1.0-smoothstep(-0.75,0.75,d):1.0;
        // GLX source pixels are already premultiplied; scale all channels.
        gl_FragColor=texture2D(image,uv)*(opacity*coverage*(mode==3?particleAlpha:1.0));
    }
}
)GLSL";
    GLuint build(GLenum type,const char* code){
        GLuint s=createShader(type);if(!s)return 0;
        source(s,1,&code,nullptr);compile(s);GLint ok=0;shaderStatus(s,0x8B81,&ok);
        if(!ok){char log[1024]{};shaderLog(s,sizeof(log),nullptr,log);std::cerr<<"Luvarek GLSL compile: "<<log<<'\n';deleteShader(s);return 0;}return s;
    }
public:
    bool init(){
        if(const char* v=std::getenv("LUVAREK_DISABLE_GLSL");v&&v[0]=='1')return false;
        if(!glGetString(0x8B8C)){while(glGetError()!=GL_NO_ERROR){}return false;}
        if(!(load(createShader,"glCreateShader")&&load(source,"glShaderSource")&&load(compile,"glCompileShader")&&load(deleteShader,"glDeleteShader")&&load(shaderStatus,"glGetShaderiv")&&load(shaderLog,"glGetShaderInfoLog")&&load(createProgram,"glCreateProgram")&&load(attach,"glAttachShader")&&load(link,"glLinkProgram")&&load(programStatus,"glGetProgramiv")&&load(programLog,"glGetProgramInfoLog")&&load(deleteProgram,"glDeleteProgram")&&load(use,"glUseProgram")&&load(location,"glGetUniformLocation")&&load(uniform1i,"glUniform1i")&&load(uniform1f,"glUniform1f")&&load(uniform2f,"glUniform2f")&&load(uniform3f,"glUniform3f")))return false;
        GLuint v=build(0x8B31,vertex),f=build(0x8B30,fragment);
        if(v&&f){program=createProgram();if(program){attach(program,v);attach(program,f);link(program);GLint ok=0;programStatus(program,0x8B82,&ok);if(!ok){char log[1024]{};programLog(program,sizeof(log),nullptr,log);std::cerr<<"Luvarek GLSL link: "<<log<<'\n';reset();}}}
        if(v)deleteShader(v);
        if(f)deleteShader(f);
        if(program){origin=location(program,"origin");extent=location(program,"extent");radius=location(program,"radius");opacity=location(program,"opacity");mode=location(program,"mode");sampler=location(program,"image");bend=location(program,"bend");auraColor=location(program,"auraColor");dustFlip=location(program,"dustFlip");motionMode=location(program,"motionMode");motionAmount=location(program,"motionAmount");if(motionMode<0||motionAmount<0||bend<0||auraColor<0||dustFlip<0){reset();}else if(origin<0||extent<0||radius<0||opacity<0||mode<0||sampler<0)reset();}
        if(glGetError()!=GL_NO_ERROR){reset();while(glGetError()!=GL_NO_ERROR){}}
        return program!=0;
    }
    bool ready()const{return program!=0;}
    void begin(float x,float y,float w,float h,float r,float a,bool shadow,float bx=0,float by=0,luvarek_motion::Pose pose={}){use(program);uniform1i(motionMode,int(pose.style));uniform1f(motionAmount,pose.amount);uniform2f(bend,bx,by);uniform2f(origin,x,y);uniform2f(extent,w,h);uniform1f(radius,r);uniform1f(opacity,a);uniform1i(mode,shadow?1:0);uniform1i(sampler,0);}
    void beginAura(float x,float y,float w,float h,float r,float a,unsigned color,float bx,float by,luvarek_motion::Pose pose={}){
        begin(x,y,w,h,r,a,false,bx,by,pose);
        uniform1i(mode,2);
        uniform3f(auraColor,float((color>>16)&255)/255.f,float((color>>8)&255)/255.f,float(color&255)/255.f);
    }
    void beginDust(float w,float h,float r,float a,bool inverted){
        begin(0,0,w,h,r,a,false);uniform1i(mode,3);uniform1f(dustFlip,inverted?0.f:1.f);
    }
    void end(){use(0);}
    // Called only with the owning GL context current.
    void reset(){if(program){use(0);deleteProgram(program);program=0;}}
};
