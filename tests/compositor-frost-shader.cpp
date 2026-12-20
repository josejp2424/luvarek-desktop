// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project GLX shader regression.
#undef NDEBUG
#include "../compositor/frost.hpp"
#include <cassert>
#include <iostream>
int main(){
    using luvarek_frost::region;
    auto r=region(10,12,20,22,64,64,8);assert(r.x==0&&r.y==20&&r.w==40&&r.h==42);
    r=region(-5,50,15,30,64,64,8,4,3);assert(r.x==0&&r.y==0&&r.w==24&&r.h==27);
    Display* d=XOpenDisplay(nullptr);if(!d)return 77;int a[]={GLX_RGBA,GLX_DOUBLEBUFFER,GLX_RED_SIZE,8,GLX_GREEN_SIZE,8,GLX_BLUE_SIZE,8,None};auto* vi=glXChooseVisual(d,DefaultScreen(d),a);if(!vi){XCloseDisplay(d);return 77;}
    auto root=DefaultRootWindow(d);XSetWindowAttributes at{};at.colormap=XCreateColormap(d,root,vi->visual,AllocNone);at.border_pixel=0;
    Window w=XCreateWindow(d,root,0,0,64,64,0,vi->depth,InputOutput,vi->visual,CWColormap|CWBorderPixel,&at);XMapWindow(d,w);XSync(d,False);
    auto ctx=glXCreateContext(d,vi,nullptr,True);if(!ctx||!glXMakeCurrent(d,w,ctx)){XCloseDisplay(d);return 77;}
    FrostShader shader;assert(shader.init());GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glViewport(0,0,64,64);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,64,64,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    auto pixel=[](int x,int y){unsigned char p[4];glReadPixels(x,64-1-y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);return int(p[0]);};
    auto draw=[&](int strength,float opacity,bool alpha,unsigned char r,unsigned char a,int radius,bool horizontal=false){
        glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_SCISSOR_TEST);if(horizontal)glScissor(0,0,64,32);else glScissor(32,0,32,64);glClearColor(1,1,1,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
        glBindTexture(GL_TEXTURE_2D,tex);unsigned char rgba[]={r,r,r,a};glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        assert(shader.begin(8,10,48,40,64,64,radius,opacity,alpha,16,strength,0,0));
        glBegin(GL_QUADS);glTexCoord2f(0,0);glVertex2f(8,10);glTexCoord2f(1,0);glVertex2f(56,10);glTexCoord2f(1,1);glVertex2f(56,50);glTexCoord2f(0,1);glVertex2f(8,50);glEnd();shader.end();glFinish();assert(glGetError()==GL_NO_ERROR);
    };
    draw(100,.7,false,96,255,0);std::cout<<"blur edge "<<pixel(31,25)<<" "<<pixel(32,25)<<" outside "<<pixel(31,55)<<" "<<pixel(32,55)<<std::endl;assert(pixel(31,25)>85&&pixel(32,25)<125&&pixel(32,25)-pixel(31,25)<35);assert(pixel(31,55)==0&&pixel(32,55)==255);
    draw(0,.7,false,96,255,0);assert(pixel(32,25)-pixel(31,25)>60);
    draw(100,1,false,96,255,0);assert(pixel(31,25)==96&&pixel(32,25)==96);
    draw(100,1,true,0,0,0);assert(pixel(31,25)==0&&pixel(32,25)==255);
    draw(100,.7,false,96,255,12);assert(pixel(8,10)==0&&pixel(55,10)==255);
    draw(100,.7,false,96,255,0,true);assert(pixel(25,31)>85&&pixel(25,32)<125&&pixel(25,32)-pixel(25,31)<35);
    shader.reset();glDeleteTextures(1,&tex);glXMakeCurrent(d,None,nullptr);glXDestroyContext(d,ctx);XFree(vi);XCloseDisplay(d);std::cout<<"Frost shader: GPU backdrop copy, edge blur, strength, opacity, ARGB holes, rounded corners and Y orientation OK\n";
}
