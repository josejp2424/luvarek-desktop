// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: pictures of windows for the taskbar preview and the overview, with or without
// a compositor. Composite keeps a window's contents in its own pixmap while it is
// redirected (automatic redirection: the X server still draws it on screen as before);
// Render scales that pixmap down on the server, so only the small picture travels.
//
// Redirection costs server memory (one window-sized pixmap per window), so it is done on
// demand and undone after a while without use; the active window stays redirected so a
// recent picture is at hand when it gets minimized. Unmapped windows (minimized, other
// desktops) have no contents: cached() keeps the last picture taken.
#pragma once
#include <QHash>
#include <QImage>
#include <QSet>
#include <QSize>
#include <cstdint>
#include <xcb/xcb.h>

namespace luvarek
{
class Thumbnails
{
  public:
    // Uses the caller's connection (not owned) and its first screen's root.
    Thumbnails(xcb_connection_t *c, xcb_window_t root);
    ~Thumbnails();
    Thumbnails(const Thumbnails &) = delete;
    Thumbnails &operator=(const Thumbnails &) = delete;
    // Composite 0.2 and Render 0.11 on this server. Without them grab() returns nothing.
    bool available() const
    {
        return composite;
    }
    // The window now, fitted inside box (never enlarged). Null when it cannot be read:
    // unmapped, gone, or no Composite. A good picture is also kept for cached().
    QImage grab(xcb_window_t w, QSize box);
    // The same, but a window that was not redirected is redirected only for this picture:
    // for a window on top (the active one) the copy is right at once, and nothing stays
    // redirected (which would cost an extra copy of every frame it draws).
    QImage snapshot(xcb_window_t w, QSize box);
    // Read a surface already redirected by the compositor; never change its redirection.
    QImage composedSnapshot(xcb_window_t w, QSize box);
    // Starts keeping the window's contents (redirects it) without reading them yet: a window
    // that was covered gets its picture right only after it has repainted (about 0.1 s).
    void prepare(xcb_window_t w);
    QImage cached(xcb_window_t w) const
    {
        return cache.value(w);
    }
    bool redirected(xcb_window_t w) const
    {
        return lastUse.contains(w);
    }
    // Windows that are gone: their redirection and picture are dropped.
    void retain(const QSet<xcb_window_t> &alive);
    // Undo redirections unused for this long, except `keep` (the active window).
    void expire(qint64 olderThanMs, xcb_window_t keep = 0);
    static QSize fitted(QSize size, QSize box);

  private:
    xcb_connection_t *c;
    xcb_window_t root;
    bool composite = false, render = false, lsb = true;
    uint32_t argb32 = 0; // Render picture format of depth-32 ARGB
    QHash<uint32_t, uint32_t> visualFormat;
    QHash<xcb_window_t, qint64> lastUse; // redirected windows, ms since epoch
    QHash<xcb_window_t, QImage> cache;
    void unredirect(xcb_window_t w);
    QImage readWindow(xcb_window_t w, QSize box);
    QImage readPixmap(uint32_t pixmap, int depth, QSize size);
};
} // namespace luvarek
