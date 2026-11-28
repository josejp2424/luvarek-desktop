// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include <QCoreApplication>
#include <QFileInfo>
#include <iostream>
int main(int argc,char** argv){QCoreApplication a(argc,argv);auto args=a.arguments();auto path=luvarek::menu::resource()+"/xdg/menus/essora-applications.menu";auto output=luvarek::menu::cache()+"/essora-menu.xml";for(int i=1;i<args.size();++i){if(args[i]=="--output"&&i+1<args.size())output=args[++i];else if(args[i]=="--rules"&&i+1<args.size())path=args[++i];else{std::cerr<<"Usage: luvarek-xdg [--rules FILE] [--output FILE]\n";return 2;}}if(!QFileInfo::exists(path)){std::cerr<<"Missing XDG rules\n";return 1;}auto groups=luvarek::menu::generate(luvarek::menu::scan(),path);if(!luvarek::menu::writeXml(output,groups))return 1;std::cout<<output.toStdString()<<'\n';}
