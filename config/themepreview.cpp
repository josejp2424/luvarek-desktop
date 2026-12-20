// SPDX-License-Identifier: GPL-3.0-or-later
#include "themepreview.hpp"
#include "../core/i18n.hpp"
#include "appearance.hpp"
#include "colorschemes.hpp"
#include "globaltheme.hpp"
#include "panelsettings.hpp"
#include "decoration.hpp"
#include "decorations.hpp"
#include "gtkintegration.hpp"
#include "logoutbackground.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSlider>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>
#include <memory>

namespace luvarek
{
namespace
{
QColor blend(QColor a, QColor b, int percent)
{
    return QColor((a.red() * (100 - percent) + b.red() * percent) / 100,
                  (a.green() * (100 - percent) + b.green() * percent) / 100,
                  (a.blue() * (100 - percent) + b.blue() * percent) / 100);
}
// The Luvarek style plugin when it is loaded in this process, otherwise Fusion,
// which it is based on.
std::unique_ptr<QStyle> previewStyle(const QString &theme)
{
    QString key;
    if (theme == "steel-green")
        key = "Luvarek-Steel-Green";
    else if (theme == "outline")
        key = "Luvarek-Outline";
    if (!key.isEmpty() && QStyleFactory::keys().contains(key, Qt::CaseInsensitive))
        return std::unique_ptr<QStyle>(QStyleFactory::create(key));
    return std::unique_ptr<QStyle>(QStyleFactory::create("Fusion"));
}
void applyStyle(QWidget *root, QStyle *style, const QPalette &palette)
{
    root->setStyle(style);
    root->setPalette(palette);
    for (auto *child : root->findChildren<QWidget *>())
    {
        child->setStyle(style);
        child->setPalette(palette);
    }
}
// Renders a real widget tree into the painter without showing it on screen.
void renderWidget(QPainter &p, QWidget *w, const QRect &area, QStyle *style,
                  const QPalette &palette)
{
    applyStyle(w, style, palette);
    w->setAttribute(Qt::WA_DontShowOnScreen);
    w->resize(area.size());
    if (w->layout())
        w->layout()->activate();
    w->ensurePolished();
    w->render(&p, area.topLeft(), QRegion(), QWidget::DrawChildren);
}
QPixmap themedIcon(const QString &name, int size, qreal dpr)
{
    auto icon = QIcon::fromTheme(name);
    if (icon.isNull())
        icon = QIcon::fromTheme("application-x-executable");
    return icon.pixmap(QSize(size, size), dpr);
}
} // namespace

namespace
{
// GTK 3.24's built-in Adwaita has no CSS file on disk; these are its public colours.
QHash<QString, QString> builtinAdwaita(bool dark)
{
    if (dark)
        return {{"theme_bg_color", "#353535"},
                {"theme_fg_color", "#eeeeec"},
                {"theme_base_color", "#2d2d2d"},
                {"theme_text_color", "#ffffff"},
                {"theme_selected_bg_color", "#15539e"},
                {"theme_selected_fg_color", "#ffffff"},
                {"borders", "#1b1b1b"},
                {"headerbar_bg_color", "#2b2b2b"}};
    return {{"theme_bg_color", "#f6f5f4"},
            {"theme_fg_color", "#2e3436"},
            {"theme_base_color", "#ffffff"},
            {"theme_text_color", "#000000"},
            {"theme_selected_bg_color", "#3584e4"},
            {"theme_selected_fg_color", "#ffffff"},
            {"borders", "#cdc7c2"},
            {"headerbar_bg_color", "#e1dedb"}};
}
// Collects @define-color in file order (a later definition wins, as in GTK) and
// follows @import of local files and of GTK's built-in Adwaita.
void collectDefines(const QString &path, QHash<QString, QString> &defs, int depth)
{
    QFile f(path);
    if (depth > 4 || !f.open(QIODevice::ReadOnly))
        return;
    const auto text = QString::fromUtf8(f.read(4 * 1024 * 1024));
    static const QRegularExpression token(
        QStringLiteral("@import\\s+url\\(\\s*[\"']?([^\"')]+)[\"']?\\s*\\)\\s*;|"
                       "@define-color\\s+([A-Za-z0-9_-]+)\\s+([^;]+);"));
    for (auto it = token.globalMatch(text); it.hasNext();)
    {
        const auto m = it.next();
        if (!m.captured(2).isEmpty())
        {
            defs.insert(m.captured(2), m.captured(3).trimmed());
            continue;
        }
        const auto url = m.captured(1).trimmed();
        if (url.startsWith("resource:///org/gtk/libgtk/theme/Adwaita/"))
        {
            const auto builtin = builtinAdwaita(url.contains("dark"));
            for (auto b = builtin.cbegin(); b != builtin.cend(); ++b)
                defs.insert(b.key(), b.value());
        }
        else if (!url.contains("://"))
            collectDefines(QFileInfo(path).dir().filePath(url), defs, depth + 1);
    }
}
QStringList splitArguments(const QString &args)
{
    QStringList out;
    int depth = 0, start = 0;
    for (int i = 0; i < args.size(); ++i)
    {
        if (args[i] == '(')
            ++depth;
        else if (args[i] == ')')
            --depth;
        else if (args[i] == ',' && depth == 0)
        {
            out << args.mid(start, i - start).trimmed();
            start = i + 1;
        }
    }
    out << args.mid(start).trimmed();
    return out;
}
// Evaluates GTK colour expressions: #hex, names, rgb()/rgba(), @references,
// mix(), shade(), alpha(), lighter(), darker() and currentColor.
QColor evaluate(QString e, const QHash<QString, QString> &defs, int depth = 0)
{
    e = e.trimmed();
    if (depth > 24 || e.isEmpty())
        return {};
    if (e.startsWith('@'))
        return defs.contains(e.mid(1)) ? evaluate(defs.value(e.mid(1)), defs, depth + 1) : QColor();
    if (e == "currentColor")
        for (const char *name : {"window_fg_color", "theme_fg_color", "fg_color"})
            if (defs.contains(name))
                return evaluate(defs.value(name), defs, depth + 1);
    const int open = e.indexOf('(');
    if (open > 0 && e.endsWith(')'))
    {
        const auto fn = e.left(open).trimmed();
        const auto a = splitArguments(e.mid(open + 1, e.size() - open - 2));
        auto number = [](QString v)
        {
            v = v.trimmed();
            return v.endsWith('%') ? v.chopped(1).toDouble() * 2.55 : v.toDouble();
        };
        if ((fn == "rgb" || fn == "rgba") && a.size() >= 3)
        {
            QColor c(qBound(0, qRound(number(a[0])), 255), qBound(0, qRound(number(a[1])), 255),
                     qBound(0, qRound(number(a[2])), 255));
            if (a.size() > 3)
                c.setAlphaF(qBound(0.0, a[3].toDouble(), 1.0));
            return c;
        }
        if (fn == "mix" && a.size() == 3)
        {
            const auto x = evaluate(a[0], defs, depth + 1), y = evaluate(a[1], defs, depth + 1);
            const double t = qBound(0.0, a[2].toDouble(), 1.0);
            if (!x.isValid() || !y.isValid())
                return {};
            return QColor::fromRgbF(
                x.redF() * (1 - t) + y.redF() * t, x.greenF() * (1 - t) + y.greenF() * t,
                x.blueF() * (1 - t) + y.blueF() * t, x.alphaF() * (1 - t) + y.alphaF() * t);
        }
        if ((fn == "shade" && a.size() == 2) ||
            ((fn == "lighter" || fn == "darker") && a.size() == 1))
        {
            const auto c = evaluate(a[0], defs, depth + 1);
            if (!c.isValid())
                return {};
            const double k = fn == "shade" ? a[1].toDouble() : fn == "lighter" ? 1.3 : 0.7;
            float h, sat, l, alpha;
            c.getHslF(&h, &sat, &l, &alpha);
            return QColor::fromHslF(h, qBound(0.0, sat * k, 1.0), qBound(0.0, l * k, 1.0), alpha);
        }
        if (fn == "alpha" && a.size() == 2)
        {
            auto c = evaluate(a[0], defs, depth + 1);
            if (c.isValid())
                c.setAlphaF(qBound(0.0, c.alphaF() * a[1].toDouble(), 1.0));
            return c;
        }
        return {};
    }
    QColor c(e);
    return c.isValid() ? c : QColor();
}
QColor over(const QColor &top, const QColor &bottom)
{
    if (!top.isValid())
        return bottom;
    const double a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + bottom.redF() * (1 - a),
                            top.greenF() * a + bottom.greenF() * (1 - a),
                            top.blueF() * a + bottom.blueF() * (1 - a));
}
} // namespace

QHash<QString, QColor> gtkThemeColors(const QString &theme)
{
    QHash<QString, QColor> colors;
    if (theme.isEmpty())
        return colors;
    QHash<QString, QString> defs;
    if (theme == "Adwaita" || theme == "Adwaita-dark")
        defs = builtinAdwaita(theme == "Adwaita-dark");
    else
        for (const auto &root : gtkThemePaths())
        {
            const auto css = root + "/" + theme + "/gtk-3.0/gtk.css";
            if (!QFileInfo::exists(css))
                continue;
            collectDefines(css, defs, 0);
            break;
        }
    for (auto it = defs.cbegin(); it != defs.cend(); ++it)
    {
        const auto c = evaluate(it.value(), defs);
        if (c.isValid())
            colors.insert(it.key(), c);
    }
    return colors;
}

GtkLook gtkLook(const QString &theme)
{
    const auto c = gtkThemeColors(theme);
    auto pick = [&](std::initializer_list<const char *> names)
    {
        for (const char *n : names)
            if (c.value(QString::fromLatin1(n)).isValid())
                return c.value(QString::fromLatin1(n));
        return QColor();
    };
    GtkLook l;
    l.window = pick({"window_bg_color", "theme_bg_color", "bg_color"});
    l.text = pick({"window_fg_color", "theme_fg_color", "fg_color"});
    l.view = pick({"view_bg_color", "theme_base_color", "base_color"});
    l.accent = pick({"accent_bg_color", "theme_selected_bg_color", "selected_bg_color"});
    if (!l.window.isValid() || !l.text.isValid() || !l.view.isValid() || !l.accent.isValid())
        return {};
    l.window = over(l.window, Qt::black);
    l.view = over(l.view, l.window);
    l.text = over(l.text, l.window);
    l.viewText = over(pick({"view_fg_color", "theme_text_color", "text_color"}), l.view);
    if (!pick({"view_fg_color", "theme_text_color", "text_color"}).isValid())
        l.viewText = l.text;
    l.accent = over(l.accent, l.view);
    const auto accentText =
        pick({"accent_fg_color", "theme_selected_fg_color", "selected_fg_color"});
    l.accentText = accentText.isValid() ? over(accentText, l.accent) : QColor(Qt::white);
    l.headerbar = over(pick({"headerbar_bg_color"}), l.window);
    l.sidebar = over(pick({"sidebar_bg_color"}), l.window);
    const auto border = pick({"borders"});
    l.border = border.isValid() ? over(border, l.window) : blend(l.window, l.text, 15);
    l.valid = true;
    return l;
}

QPalette previewPalette(const QString &theme, const QString &gtk)
{
    if (const auto *scheme = colorScheme(theme))
        return paletteFor(*scheme);
    if (theme.startsWith("external:"))
        return externalPalette(theme);
    if (theme == "gtk3")
    {
        // The selected (maybe not yet applied) GTK theme, not the colours sampled at login.
        const auto c = gtkThemeColors(gtk);
        QPalette p = gtkPalette();
        auto set = [&](std::initializer_list<QPalette::ColorRole> roles, const char *name)
        {
            const auto color = c.value(QString::fromLatin1(name));
            if (color.isValid())
                for (auto role : roles)
                    p.setColor(role, color);
        };
        set({QPalette::Window, QPalette::Button}, "theme_bg_color");
        set({QPalette::WindowText, QPalette::ButtonText}, "theme_fg_color");
        set({QPalette::Base}, "theme_base_color");
        set({QPalette::Text}, "theme_text_color");
        set({QPalette::Highlight}, "theme_selected_bg_color");
        set({QPalette::HighlightedText}, "theme_selected_fg_color");
        set({QPalette::Mid}, "borders");
        return p;
    }
    std::unique_ptr<QStyle> fusion(QStyleFactory::create("Fusion"));
    return fusion ? fusion->standardPalette() : QPalette();
}

ThemePreview::ThemePreview(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(360, 204);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void ThemePreview::setState(const PreviewState &next)
{
    if (next == state && !scene.isNull())
        return;
    state = next;
    rebuild();
    update();
}

void ThemePreview::paintEvent(QPaintEvent *)
{
    if (scene.isNull())
        return;
    QPainter p(this);
    // The scene is built at the widget's own width: drawn 1:1, never stretched.
    const QSize logical = scene.size() / scene.devicePixelRatio();
    p.drawImage(QPoint((width() - logical.width()) / 2, 0), scene);
}
void ThemePreview::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (e->size().width() == builtWidth || rebuildQueued)
        return;
    rebuildQueued = true;
    QTimer::singleShot(40, this,
                       [this]
                       {
                           rebuildQueued = false;
                           rebuild();
                           update();
                       });
}

void ThemePreview::rebuild()
{
    const qreal dpr = devicePixelRatioF() > 0 ? devicePixelRatioF() : 1.0;
    const int W = std::max(Width, width()), H = W * Height / Width;
    builtWidth = width();
    const qreal sc = qreal(W) / Width;
    auto S = [sc](int v) { return int(v * sc); };
    QImage img(QSize(W, H) * dpr, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(Qt::black);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    GlobalTheme pending;
    pending.colors = state.colors;
    const QPalette pal = state.colors.isEmpty() ? previewPalette(state.theme, state.gtk) : pending.palette();
    auto style = previewStyle(state.theme);

    // 1. Desktop: the current ROX wallpaper, as KDE uses the real wallpaper.
    if (!wallpaperLoaded)
    {
        wallpaperLoaded = true;
        const auto path = desktopWallpaper();
        if (!path.isEmpty())
            wallpaper = logoutImage(path);
    }
    const QRect desk(0, 0, W, H);
    if (!wallpaper.isNull())
    {
        const auto scaled =
            wallpaper.scaled(desk.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawImage(desk, scaled, QRect((scaled.width() - W) / 2, (scaled.height() - H) / 2, W, H));
    }
    else
    {
        QLinearGradient g(0, 0, 0, H);
        g.setColorAt(
            0, blend(pal.color(QPalette::Window), pal.color(QPalette::Highlight), 20).darker(140));
        g.setColorAt(1, pal.color(QPalette::Window).darker(160));
        p.fillRect(desk, g);
    }

    // 2. Icons of the selected theme (the global theme is restored right after).
    const auto previousTheme = QIcon::themeName();
    if (!state.icons.isEmpty())
        QIcon::setThemeName(state.icons);
    struct Item
    {
        const char *icon;
        QString label;
    };
    const std::vector<Item> items = {{"folder", luvarek::ltr("Projects")},
                                     {"folder-pictures", luvarek::ltr("Pictures")},
                                     {"folder-download", luvarek::ltr("Downloads")},
                                     {"text-x-generic", "notas.txt"},
                                     {"image-x-generic", "foto.png"},
                                     {"application-pdf", "manual.pdf"},
                                     {"utilities-terminal", luvarek::ltr("Terminal")},
                                     {"user-trash", luvarek::ltr("Trash")}};
    const int iconSize = std::clamp(S(36), 32, 48);
    std::vector<QPixmap> icons;
    for (const auto &item : items)
        icons.push_back(themedIcon(item.icon, iconSize, dpr));
    const auto panelIcons = std::vector<QPixmap>{themedIcon("system-file-manager", 22, dpr),
                                                 themedIcon("utilities-terminal", 22, dpr),
                                                 themedIcon("web-browser", 22, dpr)};
    const auto homeIcon = themedIcon("user-home", 16, dpr);
    std::vector<QPixmap> placeIcons;
    for (const char *name : {"user-home", "folder-documents", "folder-download", "user-trash"})
        placeIcons.push_back(themedIcon(name, 16, dpr));
    QIcon::setThemeName(previousTheme);

    // 3. Windows, decorated by the window manager's own renderer.
    const QColor bg = pal.color(QPalette::Active, QPalette::Window),
                 text = pal.color(QPalette::Active, QPalette::WindowText);
    const QColor inactiveBg = pal.color(QPalette::Inactive, QPalette::Window);
    const QColor inactiveText =
        blend(pal.color(QPalette::Inactive, QPalette::WindowText), inactiveBg, 25);
    const QColor outline = blend(bg, text, 20);
    const QColor activeOutline =
        state.glow ? blend(bg, pal.color(QPalette::Highlight), 60) : outline;
    const int titleH = std::clamp(state.title, 26, 56), borderW = std::clamp(state.border, 0, 12);
    const int radius = state.compositor ? std::clamp(state.radius, 0, 30) : 0;
    // 0.1.4-44: the window decoration the WM would draw (built-in when empty or missing).
    std::shared_ptr<const DecorationTheme> decoration;
    if (!state.decoration.isEmpty())
    {
        static QHash<QString, std::shared_ptr<const DecorationTheme>> loaded;
        auto it = loaded.find(state.decoration);
        if (it == loaded.end())
            it = loaded.insert(state.decoration, findDecoration(state.decoration));
        decoration = *it;
    }
    auto drawWindow = [&](const QRect &r, const QString &caption, bool active,
                          const std::function<void(const QRect &)> &content)
    {
        QPainterPath shape;
        if (radius > 0)
            shape.addRoundedRect(QRectF(r), radius, radius);
        else
            shape.addRect(QRectF(r));
        if (state.compositor && state.shadow)
        {
            // Illustrative soft shadow preview.
            p.save();
            p.setPen(Qt::NoPen);
            for (int i = 9; i >= 1; --i)
            {
                QColor c(0, 0, 0, int(255 * 0.28 * (10 - i) / 45.0));
                p.setBrush(c);
                QPainterPath s;
                s.addRoundedRect(QRectF(r).adjusted(-i - 3, -i - 3, i - 3 + 6, i - 3 + 6),
                                 radius + i, radius + i);
                p.drawPath(s);
            }
            p.restore();
        }
        p.save();
        p.setClipPath(shape);
        Engine::Decoration d{r.width(),
                             active,
                             false,
                             -1,
                             -1,
                             caption.toStdString(),
                             (active ? bg : inactiveBg).rgb() & 0xffffff,
                             (active ? text : inactiveText).rgb() & 0xffffff,
                             (active ? activeOutline : outline).rgb() & 0xffffff,
                             titleH,
                             radius,
                             borderW,
                             state.buttonsLeft};
        applyDecorationGeometry(d, decoration.get());
        d.accent = pal.color(QPalette::Active, QPalette::Highlight).rgb() & 0xffffff;
        // renderDecoration returns 0x00RRGGBB for the X11 upload; QImage::Format_RGB32
        // requires an opaque 0xff alpha byte, otherwise the title blends away.
        auto pixels = renderDecoration(d, decoration.get());
        if (pixels.size() == size_t(r.width()) * titleH)
        {
            for (auto &px : pixels)
                px |= 0xff000000u;
            QImage title(reinterpret_cast<const uchar *>(pixels.data()), r.width(), titleH,
                         r.width() * 4, QImage::Format_RGB32);
            p.drawImage(r.topLeft(), title);
        }
        const QColor edge = active ? activeOutline : outline;
        p.fillRect(QRect(r.x(), r.y() + titleH, r.width(), r.height() - titleH), edge);
        const QRect inside(r.x() + borderW, r.y() + titleH, r.width() - 2 * borderW,
                           r.height() - titleH - borderW);
        p.fillRect(inside, pal.color(QPalette::Window));
        content(inside);
        p.restore();
    };

    // Window behind: a GTK3 application in the selected GTK theme's own colours, so
    // that Qt and GTK can be compared side by side; the Qt controls when the GTK
    // theme does not say enough about its colours.
    GtkLook look;
    if (state.colors.isEmpty())
        look = gtkLook(state.gtk);
    else
    {
        // The GTK theme Luvarek generates from these colours (gtkNamedColors).
        QHash<QString, QColor> named;
        for (const auto &[key, value] : gtkNamedColors(pending.scheme()))
            named.insert(key, QColor(value));
        look.window = named.value("window_bg_color");
        look.text = named.value("window_fg_color");
        look.view = named.value("view_bg_color");
        look.viewText = named.value("view_fg_color");
        look.headerbar = named.value("headerbar_bg_color");
        look.sidebar = named.value("sidebar_bg_color");
        look.accent = named.value("accent_bg_color");
        look.accentText = named.value("accent_fg_color");
        look.border = blend(look.window, look.text, 15);
        look.valid = true;
    }
    if (look.valid)
        drawWindow(
            QRect(S(24), S(20), S(290), S(206)), luvarek::ltr("GTK app") + " · " + state.gtk,
            false,
            [&](const QRect &area)
            {
                QFont small = font();
                small.setPointSizeF(std::max(6.5, small.pointSizeF() * 0.85));
                p.setFont(small);
                const QFontMetrics fm(small);
                const int rowH = std::max(fm.height() + 8, 22);
                // The front window covers this one's right part: everything that must be
                // seen (selection, accent button) is kept on the left.
                const int barH = rowH + 12;
                // Sidebar with places, the first one selected.
                const QRect side(area.x(), area.y(), area.width() * 34 / 100, area.height() - barH);
                p.fillRect(side, look.sidebar);
                p.fillRect(QRect(side.right(), side.y(), 1, side.height()), look.border);
                const QStringList places{luvarek::ltr("Home"), luvarek::ltr("Documents"),
                                         luvarek::ltr("Downloads"), luvarek::ltr("Trash")};
                for (int i = 0; i < places.size(); ++i)
                {
                    const QRect row(side.x() + 4, side.y() + 6 + i * rowH, side.width() - 9,
                                    rowH - 2);
                    if (i == 0)
                    {
                        p.setPen(Qt::NoPen);
                        p.setBrush(look.accent);
                        p.drawRoundedRect(row, 5, 5);
                    }
                    p.drawPixmap(row.x() + 5, row.center().y() - 8, placeIcons[size_t(i)]);
                    p.setPen(i == 0 ? look.accentText : look.text);
                    p.drawText(row.adjusted(26, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft,
                               fm.elidedText(places[i], Qt::ElideRight, row.width() - 28));
                }
                // Content: a list in the view colour, one row selected.
                const QRect view(side.right() + 1, area.y(), area.right() - side.right(),
                                 side.height());
                p.fillRect(view, look.view);
                const QStringList files{"informe.odt", "foto.png", "notas.txt", "manual.pdf"};
                for (int i = 0; i < files.size(); ++i)
                {
                    const QRect row(view.x(), view.y() + 4 + i * rowH, view.width(), rowH);
                    if (i == 1)
                        p.fillRect(row, look.accent);
                    else if (i > 1)
                        p.fillRect(QRect(row.x() + 8, row.y(), row.width() - 16, 1),
                                   blend(look.view, look.viewText, 10));
                    p.setPen(i == 1 ? look.accentText : look.viewText);
                    p.drawText(row.adjusted(10, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                               files[i]);
                }
                // Buttons: a normal one and the suggested action in the accent colour.
                p.fillRect(QRect(area.x(), side.bottom() + 1, area.width(), 1), look.border);
                const int bh = rowH, by = side.bottom() + 7;
                const int bw = std::max(fm.horizontalAdvance(luvarek::ltr("Cancel")),
                                        fm.horizontalAdvance(luvarek::ltr("Apply"))) +
                               22;
                const QRect cancel(area.x() + 8, by, bw, bh), apply(cancel.right() + 7, by, bw, bh);
                p.setPen(Qt::NoPen);
                p.setBrush(blend(look.window, look.text, 12));
                p.drawRoundedRect(cancel, 5, 5);
                p.setBrush(look.accent);
                p.drawRoundedRect(apply, 5, 5);
                p.setPen(look.text);
                p.drawText(cancel, Qt::AlignCenter, luvarek::ltr("Cancel"));
                p.setPen(look.accentText);
                p.drawText(apply, Qt::AlignCenter, luvarek::ltr("Apply"));
            });
    else
        drawWindow(QRect(S(24), S(20), S(290), S(206)), luvarek::ltr("Settings"), false,
                   [&](const QRect &area)
                   {
                       QWidget w;
                       auto *v = new QVBoxLayout(&w);
                       v->setContentsMargins(12, 10, 12, 10);
                       v->setSpacing(7);
                       auto *check =
                           new QCheckBox(luvarek::ltr("Show hidden files"));
                       check->setChecked(true);
                       v->addWidget(check);
                       auto *radio = new QRadioButton(luvarek::ltr("Icons"));
                       radio->setChecked(true);
                       v->addWidget(radio);
                       v->addWidget(new QRadioButton(luvarek::ltr("List")));
                       auto *slider = new QSlider(Qt::Horizontal);
                       slider->setValue(62);
                       v->addWidget(slider);
                       auto *bar = new QProgressBar;
                       bar->setValue(70);
                       v->addWidget(bar);
                       v->addStretch();
                       renderWidget(p, &w, area, style.get(), pal);
                   });
    // Active window in front: a file view with the icon theme.
    drawWindow(
        QRect(S(192), S(54), S(388), S(246)), luvarek::ltr("Documents — ROX"), true,
        [&](const QRect &area)
        {
            QWidget top;
            auto *h = new QHBoxLayout(&top);
            h->setContentsMargins(8, 6, 8, 2);
            auto *path =
                new QLineEdit("/home/" + qEnvironmentVariable("USER", "usuario") + "/Documentos");
            path->addAction(QIcon(homeIcon), QLineEdit::LeadingPosition);
            h->addWidget(path);
            renderWidget(p, &top, QRect(area.x(), area.y(), area.width(), 36), style.get(), pal);
            // Icon grid, one item selected as in a file manager.
            const int cols = 4, cellW = area.width() / cols;
            const int cellH = std::max(iconSize + 22, (area.height() - 38 - 42) / 2);
            QFont small = font();
            small.setPointSizeF(std::max(6.5, small.pointSizeF() * 0.85));
            p.setFont(small);
            for (size_t i = 0; i < items.size(); ++i)
            {
                const int cx = area.x() + int(i % cols) * cellW,
                          cy = area.y() + 38 + int(i / cols) * cellH;
                const QRect cell(cx + 4, cy, cellW - 8, cellH - 4);
                if (i == 1)
                {
                    QColor sel = pal.color(QPalette::Highlight);
                    sel.setAlpha(90);
                    p.setPen(pal.color(QPalette::Highlight));
                    p.setBrush(sel);
                    p.drawRoundedRect(cell, 5, 5);
                }
                p.drawPixmap(cx + (cellW - iconSize) / 2, cy + 3, icons[i]);
                // Translucent selection, normal text: readable with every palette.
                p.setPen(pal.color(QPalette::WindowText));
                p.drawText(
                    QRect(cell.x(), cy + iconSize + 4, cell.width(), 18), Qt::AlignCenter,
                    QFontMetrics(small).elidedText(items[i].label, Qt::ElideRight, cell.width()));
            }
            QWidget bottom;
            auto *b = new QHBoxLayout(&bottom);
            b->setContentsMargins(8, 2, 8, 8);
            auto *hidden = new QCheckBox(luvarek::ltr("Hidden files"));
            hidden->setChecked(true);
            b->addWidget(hidden);
            b->addStretch();
            b->addWidget(new QPushButton(luvarek::ltr("Cancel")));
            auto *open = new QPushButton(luvarek::ltr("Open"));
            open->setDefault(true);
            b->addWidget(open);
            renderWidget(p, &bottom, QRect(area.x(), area.bottom() - 40, area.width(), 40),
                         style.get(), pal);
        });

    // 4. A panel strip in the same palette.
    const QRect panel(0, H - 32, W, 32);
    p.fillRect(panel, pal.color(QPalette::Window));
    p.fillRect(QRect(panel.x(), panel.y(), panel.width(), 1), blend(bg, text, 14));
    const auto menuIcon = luvarek::PanelSettings::read().icon;
    const QIcon logo(menuIcon.isEmpty() ? luvarek::defaultMenuIcon() : menuIcon);
    if (!logo.isNull())
        logo.paint(&p, QRect(8, panel.y() + 5, 22, 22));
    else
    {
        p.setPen(Qt::NoPen);
        p.setBrush(pal.color(QPalette::Highlight));
        p.drawRoundedRect(QRect(8, panel.y() + 6, 20, 20), 4, 4);
    }
    int x = 44;
    for (size_t i = 0; i < panelIcons.size(); ++i)
    {
        if (i == 0)
        {
            p.fillRect(QRect(x - 5, panel.y() + 1, 32, 31),
                       blend(bg, pal.color(QPalette::Highlight), 16));
            p.fillRect(QRect(x - 5, panel.bottom() - 1, 32, 2), pal.color(QPalette::Highlight));
        }
        p.drawPixmap(x, panel.y() + 5, panelIcons[i]);
        x += 36;
    }
    p.setPen(text);
    QFont clockFont = font();
    clockFont.setBold(true);
    p.setFont(clockFont);
    p.drawText(QRect(W - 80, panel.y(), 72, panel.height()), Qt::AlignVCenter | Qt::AlignRight,
               QLocale::system().toString(QTime::currentTime(), "HH:mm"));

    p.end();
    scene = img;
}
} // namespace luvarek
