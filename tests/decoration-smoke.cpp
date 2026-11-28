// SPDX-License-Identifier: GPL-3.0-or-later
#include "decoration.hpp"
#include <QApplication>
#include <iostream>
int main(int argc,char** argv){
    QApplication app(argc,argv);
    using luvarek::Engine;
    Engine::Decoration d{480,true,false,-1,-1,"LUVAREK — Decoration",0x1b202c,0xe6e9ed,0x9fc082};
    const auto normal=luvarek::renderDecoration(d);
    if(normal.size()!=size_t(d.width)*Engine::title){std::cerr<<"Invalid image size\n";return 1;}
    auto rounded=d;rounded.radius=12;auto round=luvarek::renderDecoration(rounded);if(round==normal||round[0]!=d.background)return 1;
    auto maximized=d;maximized.maximized=true;
    if(luvarek::renderDecoration(maximized)==normal){std::cerr<<"Maximize/restore symbols must differ\n";return 1;}
    auto hovered=d;hovered.hover=0;
    const auto hoverImage=luvarek::renderDecoration(hovered);
    if(hoverImage==normal){std::cerr<<"Missing hover effect\n";return 1;}
    hovered.pressed=0;
    if(luvarek::renderDecoration(hovered)==hoverImage){std::cerr<<"Missing pressed effect\n";return 1;}
    // dev27: buttons on the left (global themes / Config → Windows).
    auto left=d;left.buttonsLeft=true;
    if(left.buttonCenter(0)>=d.width/2||d.buttonCenter(0)<=d.width/2){std::cerr<<"Close button must be outermost on its side\n";return 1;}
    if(luvarek::renderDecoration(left)==normal){std::cerr<<"Buttons-left frame must differ\n";return 1;}
    std::cout<<"Decoration rendering smoke test passed\n";
    return 0;
}
