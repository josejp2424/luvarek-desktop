// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.hpp"
#include "flow.hpp"
#include "../core/i18n.hpp"
#include <QAction>
#include <QActionGroup>
#include <QCursor>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPolygonF>
#include <QTransform>
#include <QLinearGradient>
#include <QSet>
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
    motionTimer.setInterval(16);
    connect(&motionTimer, &QTimer::timeout, this, [this] {
        if (!isVisible() || !motionClock.isValid() || motionClock.elapsed() >= flowDuration) {
            motionTimer.stop();
            motionClock.invalidate();
            from = to;
        }
        update();
    });
}
Switcher::~Switcher() { releasePreviews(); }
void Switcher::setFlow(bool enabled, int duration)
{
    flowEnabled = enabled;
    flowDuration = std::clamp(duration, 80, 400);
}
void Switcher::releasePreviews()
{
    thumbnails.reset();
    if (previewConnection) xcb_disconnect(previewConnection);
    previewConnection = nullptr;
}
double Switcher::phase() const
{
    if (!motionClock.isValid()) return to;
    return from + (to-from)*flow::ease(double(motionClock.elapsed())/flowDuration);
}
void Switcher::captureNearby()
{
    if (!thumbnails) return;
    QSet<xcb_window_t> keep;
    for (int i=0; i<items.size(); ++i) {
        auto &item = items[i];
        if (std::abs(flow::offset(i,current,int(items.size()))) > 2.) {
            item.preview = QPixmap();
            item.attempted = false;
        } else keep.insert(item.surface);
    }
    thumbnails->retain(keep);
    // Current first, then neighbors: only five bounded snapshots per selection.
    for (int delta : {0,-1,1,-2,2}) {
        const int n = int(items.size());
        if (!n) break;
        auto &item = items[((current+delta)%n+n)%n];
        if (item.attempted || item.minimized) continue;
        item.attempted = true;
        const auto image = thumbnails->composedSnapshot(item.surface, QSize(480,300));
        if (!image.isNull()) item.preview = QPixmap::fromImage(image);
    }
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
    QSize size(count * Cell + 2 * Pad, Pad + IconSize + 18 + TitleHeight + Pad);
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1024, 768);
    if (flowActive) size = QSize(std::max(1,std::min(1050,area.width()-32)),
                                std::max(1,std::min(430,area.height()-32)));
    setGeometry(QRect(area.center() - QPoint(size.width() / 2, size.height() / 2), size));
}
void Switcher::present(const std::vector<Engine::WindowInfo> &windows, int index)
{
    motionTimer.stop();
    motionClock.invalidate();
    releasePreviews();
    flowActive = flowEnabled && windows.size()>1;
    if (flowActive) {
        int screenIndex=0;
        previewConnection=xcb_connect(nullptr,&screenIndex);
        if (previewConnection && !xcb_connection_has_error(previewConnection)) {
            auto screens=xcb_setup_roots_iterator(xcb_get_setup(previewConnection));
            while (screenIndex-- > 0 && screens.rem) xcb_screen_next(&screens);
            if (screens.rem) thumbnails=std::make_unique<Thumbnails>(previewConnection,screens.data->root);
        }
    }
    items.clear();
    for (const auto &w : windows)
    {
        Item item;
        item.surface = w.frame ? w.frame : w.win;
        item.icon = iconFor(engine, w);
        item.title = QString::fromStdString(w.title);
        if (item.title.isEmpty())
            item.title = QString::fromStdString(w.wmClass);
        item.minimized = w.minimized;
        items.push_back(item);
    }
    current = std::clamp(index, 0, std::max(0, int(items.size()) - 1));
    first = 0;
    from = to = current;
    layoutWindow();
    if (flowActive) captureNearby();
    else select(current);
    show();
    raise();
    update();
}
void Switcher::select(int index)
{
    if (items.isEmpty())
        return;
    const int next = std::clamp(index, 0, int(items.size()) - 1);
    if (flowActive) {
        if (next == current) return;
        const int n = int(items.size());
        const double old = phase();
        const double step = flow::offset(next,current,n);
        // Normalize the target to avoid drift during long keyboard autorepeat.
        const double target = current+step;
        from = next + std::clamp(old-target,-2.,2.);
        to = next;
        current = next;
        captureNearby();
        motionClock.start();
        motionTimer.start();
        update();
        return;
    }
    current = next;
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
    motionTimer.stop();
    motionClock.invalidate();
    items.clear();
    releasePreviews();
    flowActive = false;
}
void Switcher::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (flowActive) { paintFlow(p); return; }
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

void Switcher::paintFlow(QPainter &p)
{
    if (items.isEmpty()) return;
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto pal=palette();
    const QColor bg=pal.color(QPalette::Window), fg=pal.color(QPalette::WindowText),
                 accent=pal.color(QPalette::Highlight);
    QLinearGradient background(0,0,0,height());
    background.setColorAt(0,bg.lighter(108));
    background.setColorAt(1,bg.darker(112));
    p.fillRect(rect(),QBrush(background));
    p.setPen(QPen(accent,1));
    p.drawRect(rect().adjusted(0,0,-1,-1));
    const double pos=phase();
    const double cw=std::max(1.,std::min(width()*.47,height()*1.27));
    const double ch=std::max(1.,std::min(height()*.64,cw*.72));
    const double cy=height()*.46;
    struct Layer { int index; double d; };
    std::vector<Layer> layers;
    for (int i=0;i<items.size();++i) {
        const double d=flow::offset(i,pos,int(items.size()));
        if (std::abs(d)<2.55) layers.push_back({i,d});
    }
    std::stable_sort(layers.begin(),layers.end(),[](const Layer &a,const Layer &b){
        return std::abs(a.d)>std::abs(b.d);
    });
    for (const auto &layer:layers) {
        const auto &item=items[layer.index];
        const bool selected=layer.index==current;
        const auto quad=flow::project(layer.d,width()*.5,cy,cw,ch);
        QPolygonF dst,src;
        for(const auto &q:quad) dst<<QPointF(q.x,q.y);
        src<<QPointF(0,0)<<QPointF(cw,0)<<QPointF(cw,ch)<<QPointF(0,ch);
        QTransform transform;
        if (!QTransform::quadToQuad(src,dst,transform)) continue;
        p.save();
        p.setTransform(transform,true);
        p.setOpacity(std::clamp(1.-.18*std::abs(layer.d),.48,1.));
        const QRectF card(0,0,cw,ch);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.color(QPalette::Base));
        p.drawRoundedRect(card,9,9);
        QPainterPath clip; clip.addRoundedRect(card.adjusted(3,3,-3,-3),6,6);
        p.save(); p.setClipPath(clip);
        const double footer=std::min(34.,ch*.18);
        const QRectF content(8,8,std::max(1.,cw-16),std::max(1.,ch-footer-12));
        if (!item.preview.isNull()) {
            const auto sz=QSizeF(item.preview.size()).scaled(content.size(),Qt::KeepAspectRatio);
            const QRectF target(content.center()-QPointF(sz.width()/2,sz.height()/2),sz);
            p.drawPixmap(target,item.preview,QRectF(item.preview.rect()));
        } else {
            const double side=std::max(1.,std::min({96.,content.width()*.55,content.height()*.55}));
            const QRectF target(content.center()-QPointF(side/2,side/2),QSizeF(side,side));
            p.drawPixmap(target,item.icon,QRectF(item.icon.rect()));
        }
        p.fillRect(QRectF(0,ch-footer,cw,footer),bg);
        p.setPen(fg);
        const int textRoom=std::max(1,int(cw)-48);
        const QString title=QFontMetrics(p.font()).elidedText(item.title,Qt::ElideRight,textRoom);
        const double iconSide=std::max(1.,std::min(22.,footer-4));
        p.drawPixmap(QRectF(9,ch-footer+(footer-iconSide)/2,iconSide,iconSide),item.icon,QRectF(item.icon.rect()));
        p.drawText(QRectF(38,ch-footer,textRoom,footer),Qt::AlignVCenter|Qt::AlignLeft,title);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(selected?accent:pal.color(QPalette::Mid),selected?2.5:1.));
        p.drawRoundedRect(card.adjusted(1.5,1.5,-1.5,-1.5),8,8);
        p.restore();
    }
    QFont font=p.font(); font.setWeight(QFont::DemiBold); p.setFont(font);
    p.setPen(fg);
    auto title=items[current].title;
    if (items[current].minimized) title=luvarek::ltr("%1 (minimized)").arg(title);
    const QRect label(12,int(height()*.83),std::max(1,width()-24),std::max(1,int(height()*.10)));
    p.drawText(label,Qt::AlignCenter,QFontMetrics(font).elidedText(title,Qt::ElideMiddle,label.width()));
    p.setPen(accent);
    p.drawText(QRect(8,5,std::max(1,width()-16),24),Qt::AlignCenter,QStringLiteral("LUVAREK FLOW"));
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
