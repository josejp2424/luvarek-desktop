// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project backdrop filter. No external compositor code.
#pragma once
#include <algorithm>
#include <cmath>
#include <GL/gl.h>
#include <GL/glx.h>
#include <iostream>

// Copy only the visible window rectangle plus the convolution margin. Coordinates
// for the copy are bottom-left GL coordinates; the window mesh uses top-left X11.
namespace luvarek_frost {
struct Region { int x=0,y=0,w=0,h=0; bool valid() const {return w>0&&h>0;} };
inline Region region(int x,int y,int w,int h,int sw,int sh,int radius,float bx=0,float by=0){
    int px=radius+2+int(std::ceil(std::abs(bx))),py=radius+2+int(std::ceil(std::abs(by)));
    int l=std::clamp(x-px,0,sw),r=std::clamp(x+w+px,0,sw);
    int t=std::clamp(y-py,0,sh),b=std::clamp(y+h+py,0,sh);
    return {l,sh-b,r-l,b-t};
}
}
class FrostShader {
    GLuint program=0, backdrop=0;
    int tw=0,th=0,maxSize=0;
    using Create=GLuint(*)(GLenum); using Program=GLuint(*)();
    using Source=void(*)(GLuint,GLsizei,const char* const*,const GLint*);
    using Action=void(*)(GLuint); using Attach=void(*)(GLuint,GLuint);
    using ObjectStatus=void(*)(GLuint,GLenum,GLint*); using Log=void(*)(GLuint,GLsizei,GLsizei*,char*);
    using Loc=GLint(*)(GLuint,const char*); using I=void(*)(GLint,GLint);
    using F=void(*)(GLint,GLfloat); using V=void(*)(GLint,GLfloat,GLfloat);
    using Active=void(*)(GLenum);
    Create create=nullptr;Program createProgram=nullptr;Source source=nullptr;
    Action compile=nullptr,delShader=nullptr,link=nullptr,delProgram=nullptr,use=nullptr;
    Attach attach=nullptr;ObjectStatus shaderStatus=nullptr,programStatus=nullptr;Log shaderLog=nullptr,programLog=nullptr;
    Loc loc=nullptr;I integer=nullptr;F scalar=nullptr;V vec=nullptr;Active active=nullptr;
    static constexpr GLenum unit0=0x84C0,unit1=0x84C1;
    template<class T> static bool load(T& p,const char* n){p=reinterpret_cast<T>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(n)));return p!=nullptr;}
    static constexpr const char* vertex=R"GLSL(#version 120
uniform vec2 origin, extent, bend;
varying vec2 local, uv;
void main(){
    local=gl_Vertex.xy-origin; uv=gl_MultiTexCoord0.xy;
    vec2 q=clamp(local/extent,vec2(0.0),vec2(1.0));
    float edge=2.0*abs(q.x-0.5);
    vec4 pos=gl_Vertex;
    pos.xy+=bend*(0.12+0.68*q.y*q.y+0.20*edge*edge);
    gl_Position=gl_ModelViewProjectionMatrix*pos;
}
)GLSL";
    static constexpr const char* fragment=R"GLSL(#version 120
uniform sampler2D image, backdrop;
uniform vec2 extent, copyOrigin, copySize, textureSize;
uniform float radius, opacity, blurRadius, intensity, hasAlpha;
varying vec2 local, uv;
float weight(int i){return i==0?6.0:(i==1||i==-1?4.0:1.0);}
vec3 sampleBackdrop(vec2 p){
    p=clamp(p,vec2(0.5),copySize-vec2(0.5));
    return texture2D(backdrop,p/textureSize).rgb;
}
void main(){
    float r=clamp(radius,0.0,min(extent.x,extent.y)*0.5);
    vec2 q=abs(local-extent*0.5)-(extent*0.5-vec2(r));
    float d=length(max(q,vec2(0.0)))+min(max(q.x,q.y),0.0)-r;
    float cover=radius>0.0?1.0-smoothstep(-0.75,0.75,d):1.0;
    vec4 src=texture2D(image,uv);
    float sourceAlpha=mix(1.0,src.a,hasAlpha);
    float a=sourceAlpha*opacity*cover;
    // Respect transparent ARGB corners and holes; do not frost invisible shadows.
    float mask=mix(1.0,smoothstep(0.06,0.35,sourceAlpha),hasAlpha);
    float ba=(1.0-a)*cover*mask*intensity;
    vec3 rgb=src.rgb*(opacity*cover);
    if(ba>0.001){
        vec2 p=gl_FragCoord.xy-copyOrigin;
        vec3 sum=vec3(0.0);
        // Normalized 5x5 binomial kernel, adjustable sample spacing.
        for(int j=-2;j<=2;++j)for(int i=-2;i<=2;++i)
            sum+=weight(i)*weight(j)*sampleBackdrop(p+vec2(float(i),float(j))*blurRadius*0.5);
        rgb+=sum*(ba/256.0);
    }else ba=0.0;
    // Premultiplied source-over: remaining background is supplied by GL blending.
    gl_FragColor=vec4(rgb,a+ba);
}
)GLSL";
    GLuint build(GLenum type,const char* code){
        GLuint s=create(type);if(!s)return 0;source(s,1,&code,nullptr);compile(s);
        GLint ok=0;shaderStatus(s,0x8B81,&ok);if(!ok){char msg[1024]{};shaderLog(s,sizeof(msg),nullptr,msg);std::cerr<<"Luvarek Frost GLSL: "<<msg<<'\n';delShader(s);return 0;}return s;
    }
    GLint u(const char* n){return loc(program,n);}
    static void clearErrors(){for(int i=0;i<32&&glGetError()!=GL_NO_ERROR;++i){}}
public:
    bool ready()const{return program!=0;}
    bool init(){
        if(!(load(create,"glCreateShader")&&load(createProgram,"glCreateProgram")&&load(source,"glShaderSource")&&load(compile,"glCompileShader")&&load(delShader,"glDeleteShader")&&load(link,"glLinkProgram")&&load(delProgram,"glDeleteProgram")&&load(use,"glUseProgram")&&load(attach,"glAttachShader")&&load(shaderStatus,"glGetShaderiv")&&load(programStatus,"glGetProgramiv")&&load(shaderLog,"glGetShaderInfoLog")&&load(programLog,"glGetProgramInfoLog")&&load(loc,"glGetUniformLocation")&&load(integer,"glUniform1i")&&load(scalar,"glUniform1f")&&load(vec,"glUniform2f")&&load(active,"glActiveTexture")))return false;
        GLint units=0;glGetIntegerv(0x8872,&units);glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);maxSize=std::min(maxSize,4096);
        if(units<2||maxSize<1){clearErrors();return false;}
        GLuint v=build(0x8B31,vertex),f=build(0x8B30,fragment);
        if(v&&f){program=createProgram();if(program){attach(program,v);attach(program,f);link(program);GLint ok=0;programStatus(program,0x8B82,&ok);if(!ok){char msg[1024]{};programLog(program,sizeof(msg),nullptr,msg);std::cerr<<"Luvarek Frost link: "<<msg<<'\n';reset();}}}
        if(v)delShader(v);
        if(f)delShader(f);
        if(glGetError()!=GL_NO_ERROR){reset();clearErrors();}
        return ready();
    }
    // Unit zero already contains the source window. Restore it before emitting vertices.
    bool begin(int x,int y,int w,int h,int sw,int sh,int r,float opacity,bool alpha,int blur,int strength,float bx,float by){
        if(!ready())return false;
        auto c=luvarek_frost::region(x,y,w,h,sw,sh,blur,bx,by);
        if(!c.valid()||c.w>maxSize||c.h>maxSize)return false;
        active(unit1);
        if(!backdrop)glGenTextures(1,&backdrop);
        glBindTexture(GL_TEXTURE_2D,backdrop);
        if(c.w>tw||c.h>th){
            tw=std::min(maxSize,std::max(tw,((c.w+63)/64)*64));th=std::min(maxSize,std::max(th,((c.h+63)/64)*64));
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,tw,th,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        }
        glReadBuffer(GL_BACK);glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,c.x,c.y,c.w,c.h);
        active(unit0);
        if(!backdrop||glGetError()!=GL_NO_ERROR){reset();clearErrors();std::cerr<<"Luvarek Frost disabled: backdrop allocation/copy failed\n";return false;}
        use(program);integer(u("image"),0);integer(u("backdrop"),1);
        vec(u("origin"),x,y);vec(u("extent"),w,h);vec(u("bend"),bx,by);
        vec(u("copyOrigin"),c.x,c.y);vec(u("copySize"),c.w,c.h);vec(u("textureSize"),tw,th);
        scalar(u("radius"),r);scalar(u("opacity"),opacity);scalar(u("hasAlpha"),alpha?1.f:0.f);scalar(u("blurRadius"),blur);scalar(u("intensity"),strength/100.f);
        return true;
    }
    void end(){use(0);active(unit1);glBindTexture(GL_TEXTURE_2D,0);active(unit0);}
    void reset(){if(program){use(0);delProgram(program);program=0;}if(backdrop){glDeleteTextures(1,&backdrop);backdrop=0;}tw=th=0;}
};
