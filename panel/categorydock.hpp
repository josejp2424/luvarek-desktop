// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../core/panelsettings.hpp"
#include "../menu/catalog.hpp"
#include <QScrollArea>
#include <QPointer>
#include <QTimer>
#include <QFileSystemWatcher>
#include <functional>
class QGridLayout;
class QToolButton;
class QPropertyAnimation;
class QResizeEvent;
namespace luvarek {
namespace dockvisual { class Magnifier; }
// 0.1.6-dev13: applications matching a typed query, best first (name start, word start,
// name, then comment/ID). Case and accents are ignored, as in the menu search; every
// word of the query must match.
QList<menu::App> searchApps(const QList<menu::App> &apps, const QString &query);
class CategoryDock : public QScrollArea {
public:
    explicit CategoryDock(QWidget *parent=nullptr);
    ~CategoryDock() override;
    void configure(const DockSettings &settings,int extent,int maxWidth,bool top,int side=0,int cross=0);
    // 0.1.6-dev3: inside the panel the category buttons join the panel's magnified
    // row (shared); a separate dock window magnifies them by itself (nullptr).
    void shareMagnifier(dockvisual::Magnifier *shared);
    QList<QToolButton*> buttons() const;
    bool magnifies() const;
    // Free room kept left and right of the icons for the magnified row ends.
    void setEdgeRoom(int left,int right);
    std::function<void()> extentChanged, buttonsChanged;
    // 0.1.6-dev13: type-to-search. True while the strip holds the keyboard.
    bool searchReady() const { return keyGrab; }
    // Opens the search results as if this text had been typed (tests, keyboard).
    void openSearch(const QString &text);
private:
    DockSettings options;
    int extent=32, maxWidth=400, roomLeft=0, roomRight=0;
    bool top=false, animated=false;
    QWidget *strip=nullptr;
    QGridLayout *row=nullptr;
    int side=0, cross=0, lanes=1; // -1: left, +1: right, 0: horizontal
    bool vertical() const {return side!=0;}
    QPoint popupPosition(const QRect &anchor,const QSize &size,const QRect &area,int offset) const;
    QPointer<QWidget> popup, overflowPopup;
    QToolButton *back=nullptr,*forward=nullptr,*more=nullptr;
    QPropertyAnimation *scrollAnimation=nullptr;
    bool overflowed=false;
    QList<menu::Group> groups;
    QFileSystemWatcher watcher;
    QTimer debounce;
    dockvisual::Magnifier *own=nullptr;
    QPointer<dockvisual::Magnifier> shared;
    QTimer hoverDelay, hoverWatch;
    bool keyGrab=false, keySuppressed=false;
    // 0.1.6-dev14: list changed while hidden; icons still to render in the background.
    bool stale=false;
    QByteArray signature;
    QByteArray appsSignature() const;
    QStringList warmQueue;
    QTimer warmTimer;
    void warmIcons();
    QPointer<QWidget> searchHint;
    bool pointerInside() const;
    void beginHover();
    void endHover();
    void takeKeys();
    void releaseKeys();
    void showHint();
    void afterPopup();
    // 0.1.6-dev16: closes the open popup, giving the reason (LUVAREK_PANEL_TRACE=1).
    void closePopup(const char *why);
    bool configured=false;
    void reload();
    void watch();
    void applyMagnifier();
    void fit();
    void positionControls();
    void scrollBy(int delta);
    void openOverflow();
    void openGroup(const QString &id,QWidget *anchor);
protected:
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;
};
}
