// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.hpp"
#include "../core/i18n.hpp"
#include <QAction>
#include <QActionGroup>
#include <QCursor>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <algorithm>

namespace luvarek
{
namespace
{
constexpr int Cell = 96, IconSize = 48, Pad = 16, TitleHeight = 24;

QPixmap iconFor(Engine &engine, const Engine::WindowInfo &info)
{
    const auto native = engine.icon(info.win, IconSize);
    if (native.width > 0 && native.height > 0)
    {
        QImage image(native.width, native.height, QImage::Format_ARGB32);
        for (int y = 0; y < native.height; ++y)
            std::copy_n(native.argb.data() + size_t(y) * native.width, native.width,
                        reinterpret_cast<uint32_t *>(image.scanLine(y)));
        return QPixmap::fromImage(
            image.scaled(IconSize, IconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    const auto cls = QString::fromStdString(info.wmClass);
    for (const auto &name : {cls.toLower(), cls, QStringLiteral("application-x-executable")})
        if (!name.isEmpty() && QIcon::hasThemeIcon(name))
            return QIcon::fromTheme(name).pixmap(IconSize, IconSize);
    // No icon anywhere: a neutral tile with the application's initial.
    QPixmap tile(IconSize, IconSize);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    const auto pal = QGuiApplication::palette();
    p.setPen(Qt::NoPen);
    p.setBrush(pal.color(QPalette::Highlight).darker(130));
    p.drawRoundedRect(QRectF(2, 2, IconSize - 4, IconSize - 4), 10, 10);
    auto label = cls.isEmpty() ? QString::fromStdString(info.title) : cls;
    QFont font = QGuiApplication::font();
    font.setPixelSize(IconSize / 2);
    font.setBold(true);
    p.setFont(font);
    p.setPen(pal.color(QPalette::HighlightedText));
    p.drawText(tile.rect(), Qt::AlignCenter,
               label.isEmpty() ? QStringLiteral("?") : label.left(1).toUpper());
    return tile;
}
} // namespace

Switcher::Switcher(Engine &e)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::X11BypassWindowManagerHint |
                           Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus),
      engine(e)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_X11DoNotAcceptFocus);
    setFocusPolicy(Qt::NoFocus);
    setWindowTitle("Luvarek Switcher");
}
int Switcher::visibleCount() const
{
    const auto *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const int room = screen ? screen->availableGeometry().width() - 2 * Pad - 80 : 800;
    return std::clamp(room / Cell, 1, std::max(1, int(items.size())));
}
void Switcher::layoutWindow()
{
    const int count = visibleCount();
    const QSize size(count * Cell + 2 * Pad, Pad + IconSize + 18 + TitleHeight + Pad);
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1024, 768);
    setGeometry(QRect(area.center() - QPoint(size.width() / 2, size.height() / 2), size));
}
void Switcher::present(const std::vector<Engine::WindowInfo> &windows, int index)
{
    items.clear();
    for (const auto &w : windows)
    {
        Item item;
        item.icon = iconFor(engine, w);
        item.title = QString::fromStdString(w.title);
        if (item.title.isEmpty())
            item.title = QString::fromStdString(w.wmClass);
        item.minimized = w.minimized;
        items.push_back(item);
    }
    current = std::clamp(index, 0, std::max(0, int(items.size()) - 1));
    first = 0;
    layoutWindow();
    select(current);
    show();
    raise();
}
void Switcher::select(int index)
{
    if (items.isEmpty())
        return;
    current = std::clamp(index, 0, int(items.size()) - 1);
    const int count = visibleCount();
    if (current < first)
        first = current;
    else if (current >= first + count)
        first = current - count + 1;
    update();
}
void Switcher::dismiss()
{
    hide();
    items.clear();
}
void Switcher::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto pal = palette();
    const QColor bg = pal.color(QPalette::Window), fg = pal.color(QPalette::WindowText),
                 accent = pal.color(QPalette::Highlight);
    p.fillRect(rect(), bg);
    QColor edge = accent;
    edge.setAlpha(180);
    p.setPen(QPen(edge, 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    const int count = visibleCount();
    for (int i = first; i < std::min(int(items.size()), first + count); ++i)
    {
        const int x = Pad + (i - first) * Cell;
        const QRect cell(x + 4, Pad - 6, Cell - 8, IconSize + 12);
        if (i == current)
        {
            QColor fill = accent;
            fill.setAlpha(70);
            p.setPen(QPen(accent, 2));
            p.setBrush(fill);
            p.drawRoundedRect(cell, 8, 8);
        }
        p.setOpacity(items[i].minimized ? 0.5 : 1.0);
        p.drawPixmap(x + (Cell - IconSize) / 2, Pad, items[i].icon);
        p.setOpacity(1.0);
    }
    if (first > 0 || first + count < items.size())
    {
        p.setPen(fg);
        if (first > 0)
            p.drawText(QRect(2, Pad, Pad - 2, IconSize), Qt::AlignCenter, "‹");
        if (first + count < items.size())
            p.drawText(QRect(width() - Pad, Pad, Pad - 2, IconSize), Qt::AlignCenter, "›");
    }
    if (current < items.size())
    {
        QFont font = p.font();
        font.setWeight(QFont::Medium);
        p.setFont(font);
        p.setPen(fg);
        const QRect titleRect(Pad, Pad + IconSize + 14, width() - 2 * Pad, TitleHeight);
        auto title = items[current].title;
        if (items[current].minimized)
            title = luvarek::ltr("%1 (minimized)").arg(title);
        p.drawText(titleRect, Qt::AlignCenter,
                   QFontMetrics(font).elidedText(title, Qt::ElideMiddle, titleRect.width()));
    }
}

void showWindowMenu(Engine &engine, xcb_window_t window, int x, int y,
                    const Engine::MenuState &state)
{
    using Action = Engine::Action;
    QMenu menu;
    auto add = [&](const char *icon, const QString &text, Action action, bool enabled = true)
    {
        auto *a = menu.addAction(QIcon::fromTheme(icon), text);
        a->setEnabled(enabled);
        QObject::connect(a, &QAction::triggered,
                         [&engine, window, action] { engine.perform(window, action); });
        return a;
    };
    add("window-minimize", luvarek::ltr("Mi&nimize"), Action::Minimize);
    add(state.maximized ? "window-restore" : "window-maximize",
        state.maximized ? luvarek::ltr("&Restore") : luvarek::ltr("Ma&ximize"),
        Action::ToggleMaximize, state.resizable);
    menu.addSeparator();
    auto *above = add("window-keep-above", luvarek::ltr("Keep &above others"),
                      Action::ToggleAbove);
    above->setCheckable(true);
    above->setChecked(state.above);
    auto *sticky = add("window-pin", luvarek::ltr("On &all desktops"),
                       Action::ToggleSticky);
    sticky->setCheckable(true);
    sticky->setChecked(state.sticky);
    if (state.desktops > 1)
    {
        auto *desks = menu.addMenu(luvarek::ltr("Move to &desktop"));
        auto *group = new QActionGroup(desks);
        for (int i = 0; i < state.desktops; ++i)
        {
            auto *a = desks->addAction(luvarek::ltr("Desktop %1").arg(i + 1));
            a->setCheckable(true);
            a->setChecked(!state.sticky && i == state.desktop);
            group->addAction(a);
            QObject::connect(a, &QAction::triggered, [&engine, window, i]
                             { engine.perform(window, Action::ToDesktop, i); });
        }
    }
    menu.addSeparator();
    add("transform-move", luvarek::ltr("&Move"), Action::Move);
    add("transform-scale", luvarek::ltr("Re&size"), Action::Resize, state.resizable);
    menu.addSeparator();
    auto *close = add("window-close", luvarek::ltr("&Close"), Action::Close);
    close->setShortcut(QKeySequence("Alt+F4"));
    menu.exec(QPoint(x, y));
}
} // namespace luvarek
