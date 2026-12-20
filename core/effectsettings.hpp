// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "effectpolicy.hpp"
#include <QSettings>
#include <QStringList>
namespace luvarek::effects {
// 0.1.4-39: direct full-screen is on by default, but a default the user never chose yields to
// Orbit silently (no repair, no notice, nothing written). An explicit choice keeps the policy.
inline bool directFullscreen(QSettings& s){const QString key=QStringLiteral("Compositor/UnredirectFullscreen");return s.contains(key)?s.value(key).toBool():!s.value("Compositor/Orbit",false).toBool();}
inline unsigned read(QSettings& s){return (s.value("Compositor/Orbit",false).toBool()?unsigned(Orbit):0u)|(s.value("Compositor/Panorama",false).toBool()?unsigned(Panorama):0u)|(s.value("Compositor/Dust",false).toBool()?unsigned(Dust):0u)|(s.value("Compositor/Animations",false).toBool()&&s.value("Compositor/MotionClose","fade").toString()!="fade"?unsigned(MotionClose):0u)|(directFullscreen(s)?unsigned(Direct):0u);}
inline const char* id(Flag flag){switch(flag){case Orbit:return "orbit";case Panorama:return "panorama";case Dust:return "dust";case MotionClose:return "motion-close";case Direct:return "direct";}return "";}
inline constexpr Flag flags[]={Orbit,Panorama,Dust,MotionClose,Direct};
inline unsigned repair(QSettings& s){const auto old=read(s), now=normalize(old), removed=old&~now;if(!removed)return 0;
    if(removed&Panorama)s.setValue("Compositor/Panorama",false);
    if(removed&Direct)s.setValue("Compositor/UnredirectFullscreen",false);
    if(removed&MotionClose)s.setValue("Compositor/MotionClose","fade");
    auto notes=s.value("Compositor/CompatibilityNotice").toStringList();
    for(auto f:flags)if(removed&f){const auto name=QString::fromLatin1(id(f));if(!notes.contains(name))notes<<name;}
    s.setValue("Compositor/CompatibilityNotice",notes);s.sync();return removed;
}
}
