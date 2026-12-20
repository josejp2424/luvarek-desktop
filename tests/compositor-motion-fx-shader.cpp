// SPDX-License-Identifier: GPL-3.0-or-later
// Original shader regression on a disposable X/GLX display; no compositor or Qt needed.
#include "../compositor/native_shader.hpp"
#include <X11/Xutil.h>
#include <cassert>
#include <array>
#include <iostream>
int main(){
    auto* d=XOpenDisplay(nullptr);if(!d)return 1;
    int attrs[]={GLX_RGBA,GLX_DOUBLEBUFFER,GLX_RED_SIZE,8,GLX_GREEN_SIZE,8,GLX_BLUE_SIZE,8,None};
    auto* v=glXChooseVisual(d,DefaultScreen(d),attrs);if(!v)return 2;
    auto root=DefaultRootWindow(d);XSetWindowAttributes a{};a.colormap=XCreateColormap(d,root,v->visual,AllocNone);a.border_pixel=0;
    Window w=XCreateWindow(d,root,0,0,128,128,0,v->depth,InputOutput,v->visual,CWColormap|CWBorderPixel,&a);XMapWindow(d,w);XSync(d,False);
    auto ctx=glXCreateContext(d,v,nullptr,True);if(!ctx||!glXMakeCurrent(d,w,ctx))return 3;
    NativeShader shader;if(!shader.init())return 4;
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    unsigned char rgba[]={255,0,0,255};glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glViewport(0,0,128,128);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,128,128,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glReadBuffer(GL_BACK);
    struct Bounds{int x1=128,y1=128,x2=0,y2=0,count=0;};
    auto render=[&](luvarek_motion::Style style,float amount){glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        shader.begin(24,16,80,64,0,1,false,0,0,{style,amount});
        for(int j=0;j<16;++j){glBegin(GL_QUADS);for(int i=0;i<16;++i){for(auto p:std::array<std::array<int,2>,4>{{{i,j},{i+1,j},{i+1,j+1},{i,j+1}}}){float u=p[0]/16.f,t=p[1]/16.f;glTexCoord2f(u,t);glVertex2f(24+80*u,16+64*t);}}glEnd();}
        shader.end();glFinish();std::array<unsigned char,128*128*4> pix{};glReadPixels(0,0,128,128,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());if(glGetError()!=GL_NO_ERROR)std::abort();Bounds b;
        for(int y=0;y<128;++y)for(int x=0;x<128;++x)if(pix[((127-y)*128+x)*4]>128){++b.count;b.x1=std::min(b.x1,x);b.x2=std::max(b.x2,x);b.y1=std::min(b.y1,y);b.y2=std::max(b.y2,y);}
        return b;};
    using S=luvarek_motion::Style;auto normal=render(S::fade,0);if(normal.count!=5120)return 5;
    for(auto style:{S::zoom,S::slide,S::fold,S::magic}){auto base=render(style,0),mid=render(style,.6f);if(base.count!=normal.count||base.x1!=normal.x1||base.y1!=normal.y1||mid.count==0)return 6;
        std::cout<<int(style)<<": "<<mid.count<<" pixels, bounds "<<mid.x1<<","<<mid.y1<<"–"<<mid.x2<<","<<mid.y2<<'\n';
        if(style==S::slide){if(mid.count!=normal.count||mid.y1<=normal.y1||mid.x1!=normal.x1)return 7;}else if(mid.count>=normal.count||mid.x1<=normal.x1)return 8;}
    auto reset=render(S::fade,0);if(reset.count!=normal.count||reset.y1!=normal.y1)return 9;
    shader.reset();glDeleteTextures(1,&tex);glXMakeCurrent(d,None,nullptr);glXDestroyContext(d,ctx);XFree(v);XDestroyWindow(d,w);XCloseDisplay(d);std::cout<<"All Motion FX shaders render distinct geometry and return to the original rectangle\n";
}
