// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QApplication>
#include <QIcon>
#include <QPixmap>
#include <cmath>
#include <QPainter>
#include <QScreen>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QWidget>
#include <QWindow>
#include <QHash>
#include <QByteArray>
#include <QRegion>
#include <QEasingCurve>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <xcb/xcb.h>

namespace luvarek::dockvisual {
// 0.1.6-dev16: one private X connection for the whole process, opened on first use. Both
// helpers below opened and closed a new connection on every call, and the panel asks for
// the compositor every 1.2 s.
inline xcb_connection_t *helperConnection(int *screen=nullptr) {
    static int number=0;
    static xcb_connection_t *c=nullptr;
    if (c && xcb_connection_has_error(c)) { xcb_disconnect(c); c=nullptr; }
    if (!c) c=xcb_connect(nullptr,&number);
    if (screen) *screen=number;
    return c && !xcb_connection_has_error(c) ? c : nullptr;
}
inline xcb_atom_t helperAtom(xcb_connection_t *c,const QByteArray &name) {
    static QHash<QByteArray,xcb_atom_t> known;
    static xcb_connection_t *owner=nullptr;
    if (owner!=c) { known.clear(); owner=c; }
    if (known.contains(name)) return known.value(name);
    auto *a=xcb_intern_atom_reply(c,xcb_intern_atom(c,0,name.size(),name.constData()),nullptr);
    const xcb_atom_t value=a?a->atom:XCB_NONE; std::free(a);
    if (value!=XCB_NONE) known.insert(name,value);
    return value;
}
// The compositor may be restarted while the session is running. Never infer
// ARGB support just from the configured backend (it can fall back or fail).
inline bool composited() {
    if (QGuiApplication::platformName() != "xcb") return false;
    int screen=0;
    auto *c=helperConnection(&screen);
    if (!c) return false;
    const xcb_atom_t atom=helperAtom(c,QByteArray("_NET_WM_CM_S")+QByteArray::number(screen));
    if (atom==XCB_NONE) return false;
    auto *owner=xcb_get_selection_owner_reply(c,xcb_get_selection_owner(c,atom),nullptr);
    const bool result=owner&&owner->owner!=XCB_NONE;
    std::free(owner);return result;
}
// Suppress the compositor's rectangular window shadow on a floating icon or
// a transparent category popup. This property is already understood by Luvarek.
// 0.1.6-dev3: call it after the first show(). Qt recreates the X window of a translucent
// Qt::ToolTip/Popup when it is first shown and QWidget::winId() keeps the old id; only
// QWindow::winId() names the window on screen. The compositor rereads the property of a
// mapped window, so marking it right after show() is enough.
inline void markBare(QWidget *w) {
    if (QGuiApplication::platformName()!="xcb") return;
    auto *c=helperConnection();
    if(!c)return;
    const xcb_atom_t a=helperAtom(c,QByteArrayLiteral("_LUVAREK_BARE"));
    if(a!=XCB_NONE){const uint32_t value=1;const auto id=xcb_window_t(w->windowHandle()&&w->windowHandle()->handle()?w->windowHandle()->winId():w->winId());QGuiApplication::sync();
        xcb_change_property(c,XCB_PROP_MODE_REPLACE,id,a,XCB_ATOM_CARDINAL,32,1,&value);
        // Round trip before mapping; the other X connection must see the property.
        std::free(xcb_get_input_focus_reply(c,xcb_get_input_focus(c),nullptr));}
}
inline QString glassStyle(const QString &id,const QPalette &palette,bool alpha) {
    const QColor bg=palette.color(QPalette::Window), edge=palette.color(QPalette::WindowText);
    return QStringLiteral("QWidget#%1 { background: rgba(%2,%3,%4,%5); border: 1px solid rgba(%6,%7,%8,%9); border-radius: 14px; }")
        .arg(id).arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(alpha?148:255)
        .arg(edge.red()).arg(edge.green()).arg(edge.blue()).arg(alpha?65:110);
}
}
