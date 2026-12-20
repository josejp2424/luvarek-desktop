// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QHash>
#include <QImage>
#include <QPalette>
#include <QPixmap>
#include <QString>
#include <QJsonObject>
#include <QWidget>

namespace luvarek
{
// Everything the preview needs, taken from the (unsaved) controls of Luvarek Config.
struct PreviewState
{
    QString theme; // appearance key: steel-green, outline, gtk3, system, external:…
    QString icons; // icon theme name
    QString gtk;   // GTK theme name
    bool compositor = false, shadow = true, glow = true;
    int radius = 12, border = 2, title = 36;
    // dev27: a global theme that is not applied yet: its colours (format-2 "colors")
    // and button side; the GTK window is drawn from the GTK theme it would generate.
    QJsonObject colors;
    bool buttonsLeft = false;
    QString decoration; // 0.1.4-44: window decoration id, empty = built-in
    bool operator==(const PreviewState &) const = default;
};

// Named colours (@define-color) of a GTK3 theme, e.g. theme_bg_color, evaluated
// (references, mix(), shade(), alpha()…); GTK's built-in Adwaita included.
QHash<QString, QColor> gtkThemeColors(const QString &theme);
// The few colours a GTK3 window is made of; valid=false when the theme does not
// define enough of them to draw it honestly.
struct GtkLook
{
    bool valid = false;
    QColor window, text, view, viewText, headerbar, sidebar, accent, accentText, border;
};
GtkLook gtkLook(const QString &theme);
QPalette previewPalette(const QString &theme, const QString &gtk);

// A miniature desktop drawn with the real pieces: the window manager's own title
// bar renderer, real Qt widgets in the chosen palette and style, icons from the
// chosen icon theme, and the compositor's corner radius and shadow.
class ThemePreview final : public QWidget
{
  public:
    explicit ThemePreview(QWidget *parent = nullptr);
    void setState(const PreviewState &state);
    QImage image() const
    {
        return scene;
    }
    QSize sizeHint() const override
    {
        return {Width, Height};
    }
    bool hasHeightForWidth() const override
    {
        return true;
    }
    int heightForWidth(int w) const override
    {
        return w * Height / Width;
    }
    static constexpr int Width = 600, Height = 340;

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

  private:
    PreviewState state;
    QImage scene, wallpaper;
    bool wallpaperLoaded = false, rebuildQueued = false;
    int builtWidth = 0;
    void rebuild();
};
} // namespace luvarek
