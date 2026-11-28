// SPDX-License-Identifier: GPL-3.0-or-later
#include "autostart.hpp"
#include "core.hpp"
#include <QCoreApplication>
#include <QProcess>
#include <QTextStream>
int main(int argc,char** argv){QCoreApplication app(argc,argv);luvarek::setupApplication();QTextStream out(stdout),err(stderr);auto args=app.arguments();if(args.contains("--help")){out<<"Usage: luvarek-autostart [--list]\n";return 0;}bool list=args.contains("--list");int failed=0;for(const auto& e:luvarek::startupEntries()){if(list){out<<(e.reason.isEmpty()?"[*] ":"[ ] ")<<e.name<<" — "<<e.file;if(!e.reason.isEmpty())out<<" ("<<e.reason<<")";out<<'\n';}else if(e.reason.isEmpty()&&!QProcess::startDetached(e.program,e.args,e.working)){err<<"Autostart failed: "<<e.file<<'\n';++failed;}}return failed?1:0;}
