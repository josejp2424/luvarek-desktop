// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.4-44: Luvarek window decorations. A decoration is data only — decoration.json and
// SVG or PNG images, never code — in its own folder:
//
//   ~/.local/share/luvarek/decorations/<id>/   (user)
//   /usr/share/luvarek/decorations/<id>/       (luvarek-artwork)
//
// decoration.json (format 1):
//   {"format": 1, "id": "aquarelle", "name": "Aquarelle", "version": "1.0.0",
//    "author": "…", "license": "GPL-3.0-only", "description": "…",
//    "translations": {"es": {"name": "…", "description": "…"}},
//    "layout": "CNX:T:",                       // Emerald-style, see below
//    "title": {"align": "center", "weight": "bold", "outline": true, "separator": false,
//              "background": "title.svg", "slice": [96, 160], "mirror": true},
//    "buttons": {"width": 30, "margin": 4, "close": "close.svg", "maximize": "maximize.svg",
//                "restore": "restore.svg", "minimize": "minimize.svg"}}
//
// layout: like Emerald's title_object_layout, "left:center:right" with C close, X maximize,
// N minimize and T title. The three buttons go together on one side ("CNX:T:" or ":T:NXC");
// what counts is their order from the outermost one. Config's "buttons on the left" switch
// (or a global theme) chooses the side; on the other side the order is mirrored, so close
// stays outermost, and so is the title background unless title.mirror is false.
//
// Button images are horizontal strips of square frames: 3 frames (normal, hover, pressed)
// or 6 (active normal, hover, pressed, then inactive normal, hover, pressed). The title
// background is drawn 3-slice: the first slice[0] and last slice[1] units keep their aspect,
// the middle is stretched. An SVG can follow the desktop colours with KDE's convention:
// a <style id="current-color-scheme"> whose classes ColorScheme-Text, -Background,
// -Highlight, -HighlightedText and -NegativeText are filled in for each window state, and
// elements with fill="currentColor" class="ColorScheme-Text" (etc.); currentColor is not
// resolved inside gradient stops by QtSvg, use opacity steps instead. In inactive windows
// Highlight is the accent mixed halfway with the title background. PNG images keep their
// own colours. The window manager draws decorations itself, on the CPU, so they look the
// same with the XRender or OpenGL compositor and without any compositor.
#pragma once
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QString>
#include <array>
#include <memory>
#include <optional>

namespace luvarek
{
struct DecorationColors
{
    unsigned text = 0xffffff, background = 0x303030, highlight = 0x1e9ab0,
             highlightedText = 0xffffff, negative = 0xda4453;
};

struct DecorationAsset
{
    QString file;      // name inside the decoration folder
    QByteArray svg;    // SVG source (empty for PNG)
    QImage png;        // PNG image (null for SVG)
    double width = 0, height = 0; // natural size: viewBox for SVG, pixels for PNG
    int frames = 1;    // buttons: 3 or 6
    bool valid() const { return width > 0 && height > 0; }
    bool isSvg() const { return !svg.isEmpty(); }
};

struct DecorationTheme
{
    enum Button { Close = 0, Maximize = 1, Minimize = 2, Restore = 3 };
    QString id, name, version, author, license, description, dir;
    QJsonObject translations;
    bool system = false;
    QString layout = ":T:NXC";
    bool layoutLeft = false;            // the side the layout puts the buttons on
    std::array<int, 3> rank{0, 1, 2};   // rank[button] = slot, 0 = outermost (close, max, min)
    bool alignCenter = true;
    int weight = 500;                   // QFont::Weight
    bool outline = true, separator = true;
    bool mirror = true;                 // mirror the title background with the buttons
    int buttonWidth = 32, buttonMargin = 0;
    std::array<DecorationAsset, 4> buttons; // close, maximize, minimize, restore (optional)
    DecorationAsset title, inactiveTitle; // optional; inactive may have its own image
    QString activeText, inactiveText; // optional fixed caption colors
    int preferredHeight=-1, preferredBorder=-1, preferredRadius=-1; // optional Config defaults
    double sliceLeft = 0, sliceRight = 0;

    QString displayName(const QString &locale = {}) const;
    QString displayDescription(const QString &locale = {}) const;
    bool gpl3() const;
    // A button frame or the title background, rasterized at a size for some colours.
    // Results are cached (the WM paints the same few sizes over and over).
    QImage image(const DecorationAsset &asset, QSize size, const DecorationColors &colors) const;

  private:
    mutable QMutex lock;
    mutable QHash<QString, QImage> cache;
};

// "CNX:T:" → side and rank; false when it is not a supported layout.
bool parseDecorationLayout(const QString &layout, bool *left, std::array<int, 3> *rank);
// The <style id="current-color-scheme"> of an SVG filled in with these colours.
QByteArray applyDecorationColors(const QByteArray &svg, const DecorationColors &colors);

QString userDecorationDir();
QStringList decorationRoots(); // LUVAREK_DECORATIONS_DIR first (tests), then user, then system
std::shared_ptr<const DecorationTheme> loadDecoration(const QString &dir, QString *error = nullptr);
QList<std::shared_ptr<const DecorationTheme>> decorations(); // by id, a user copy shadows a system one
std::shared_ptr<const DecorationTheme> findDecoration(const QString &id, QString *error = nullptr);
bool validDecorationId(const QString &id);
} // namespace luvarek
