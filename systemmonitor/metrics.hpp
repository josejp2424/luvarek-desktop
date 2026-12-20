// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QFile>
#include <QStringList>
#include <QHash>
#include <QRegularExpression>
namespace monitor {
inline QString read(const QString& p){QFile f(p);return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()).trimmed():QString();}
inline QStringList fields(const QString& s){return s.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);}
struct Cpu {quint64 total=0,idle=0;};
inline Cpu cpu(){auto a=fields(read("/proc/stat").section('\n',0,0));Cpu c;if(a.size()<9)return c;for(int i=1;i<=8;++i)c.total+=a[i].toULongLong();c.idle=a[4].toULongLong()+a[5].toULongLong();return c;}
inline double percent(Cpu a,Cpu b){if(b.total<=a.total||b.idle<a.idle)return -1;return 100.0*(1.0-double(b.idle-a.idle)/double(b.total-a.total));}
inline QHash<QString,quint64> memory(){QHash<QString,quint64> m;for(auto l:read("/proc/meminfo").split('\n')){auto a=fields(l);if(a.size()>1)m[a[0].chopped(1)]=a[1].toULongLong();}return m;}
inline QString ram(){auto m=memory();auto t=m.value("MemTotal"),a=m.value("MemAvailable");return t&&a<=t?QString::number(100.0*(t-a)/t,'f',1)+"%":QStringLiteral("N/A");}
}
