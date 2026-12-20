// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QColor>
#include <QBrush>
#include <QRectF>
#include <QString>
namespace luvarek::paneltheme {
inline QColor background() { return QColor("#122121"); }
inline QColor foreground() { return QColor("#E4ECE7"); }
inline QColor accent() { return QColor("#A1C124"); }
inline QColor accentText() { return QColor("#17210B"); }
inline QColor edge() { return QColor("#77905F"); }
inline QColor buttonTop() { return QColor("#405B3C"); }
inline QColor buttonBottom() { return QColor("#233A2A"); }
inline QLinearGradient gradient(const QRectF &rect) {
    QLinearGradient g(rect.topLeft(), rect.bottomLeft());
    g.setColorAt(0, buttonTop()); g.setColorAt(1, buttonBottom()); return g;
}
inline QString essoraStyle() {
    return QStringLiteral(
        "QWidget#luvarekPanel { background: %1; }"
        "QToolButton[panelControl=\"true\"], QPushButton[panelControl=\"true\"] {"
        " background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %2,stop:1 %3);"
        " color: %4; border: 1px solid %5; border-radius: 7px; padding: 1px 4px; margin: 1px; }"
        "QToolButton[panelControl=\"true\"][panelRole=\"menu\"] { border-radius: 14px; padding: 1px 8px; font-weight: bold; }"
        "QToolButton[panelControl=\"true\"][panelRole=\"launcher\"] { padding: 0 1px; }"
        "QToolButton[panelControl=\"true\"][panelRole=\"tray\"] { padding: 0; border-radius: 6px; }"
        "QPushButton[panelControl=\"true\"][panelRole=\"clock\"] { background: transparent; border: 0; font-weight: bold; }"
        "QToolButton[panelControl=\"true\"][panelRole=\"workspace\"] { background: #203431; border: 1px solid #344D46; border-radius: 5px; padding: 0; margin: 0; }"
        "QToolButton[panelControl=\"true\"]:hover, QPushButton[panelControl=\"true\"]:hover { background: #4A633D; border-color: %6; }"
        "QToolButton[panelControl=\"true\"]:pressed, QPushButton[panelControl=\"true\"]:pressed { background: #314828; }"
        "QToolButton[panelControl=\"true\"]:checked, QPushButton[panelControl=\"true\"]:checked { background: %6; color: %7; border-color: %6; }"
        "QToolButton[panelControl=\"true\"][attention=\"true\"] { background: #6C4928; border-color: #E09A2E; }"
    ).arg(background().name(), buttonTop().name(), buttonBottom().name(), foreground().name(), edge().name(), accent().name(), accentText().name());
}
}
