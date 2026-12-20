// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.hpp"
#include "windowfit.hpp"
#include "appearance.hpp"
#include "i18n.hpp"
#include <QtWidgets>
#include <QUrl>
#include <QScreen>
#include <QTimer>
#include <QStandardPaths>
#include <QDesktopServices>
#include "donate.hpp"

namespace {
// These paragraphs use the same Qt Linguist catalog as the rest of the desktop.
static const char *const details[] = {
    LTR_NOOP("The project was not abandoned: the idea needed a desktop surface, not just a window manager. By giving ROX-Filer2-Qt responsibility for wallpaper, drive icons and file management, LUVAREK could concentrate on managing windows, workspaces, panels and the session. Both projects retain their own development and releases."),
    LTR_NOOP("Liberty means choosing how your desktop works; Unity means making its components feel consistent. Vision is the direction of the project, Autonomy is avoiding unnecessary dependencies, and Respect means honoring user choices and upstream authors. Exploration and Knowledge describe the freedom to experiment, learn and share improvements."),
    LTR_NOOP("The overview is different from snapping. Rest the pointer briefly in the upper-left outer corner without pressing a mouse button. A view of the current workspace opens with window thumbnails and a row of workspaces. Click a window to activate it, drag it to another workspace, type to search, or press Esc to return. The corner can be disabled in Panel settings and is ignored during fullscreen use."),
    LTR_NOOP("For snapping, drag a window by its title bar. Left and right edges occupy half the available screen; the four corners occupy quarters; the top edge maximizes. An outline shows the target before release. Pull a tiled window away to restore it, or resize a shared edge to adjust neighboring tiled windows together. Alt+Tab switches windows, Super+D shows the desktop, and Super+Shift+Left/Right moves a window between monitors."),
    LTR_NOOP("The panel can be arranged in Config: choose its position, width, height, icon sizes and the order of menu, launchers, tasks, tray, clock, CPU meter, separators and flexible spaces. Workspace sections show their own tasks. Right-click a launcher to edit, move or remove it; right-click an application in the menu to pin it. Drop local desktop files or executables to add them without an editing mode."),
    LTR_NOOP("The menu groups applications by category and offers favorites, recommendations, search and alternative layouts. The resident menu refreshes when applications are installed or removed. Alt+Space or Alt+F2 opens the command launcher: search programs, recent files and configuration pages, calculate expressions, convert units, or run a command. The task previews show media playback controls when the application provides MPRIS."),
    LTR_NOOP("Click the clock for the calendar, recent notifications and optional Google News headlines by region. Scroll over the volume icon to adjust sound by five percent per step, middle-click to mute, or open the mixer and select an output. Battery information, brightness, keyboard layouts and hardware media keys appear or work when the relevant services and tools are available."),
    LTR_NOOP("Global themes coordinate Qt6 colors, matching GTK3 styles, window decorations, menu, icons, cursors, notifications and optionally the panel. Luvarek is the default for new users; Marge, Ned, four Aquarelle Dyno variants and Dark Teal Collection are also included. Existing preferences are preserved. Preview changes in Config, create a theme from your desktop, and import or export .luvarek-theme files with author credits and licenses. GTK4/libadwaita is not fully themed."),
    LTR_NOOP("ROX-Filer2-Qt supplies the desktop background and storage icons. LUVAREK adds a lightweight clock or system-monitor widget above that background and below normal windows. Choose its position, width, refresh interval, CPU and memory information, optional weather and independent colors. Luvarek Compositor can add rounded corners, soft shadows and transparency; it is optional and windows are opaque by default."),
    LTR_NOOP("Notifications have configurable position, monitor, duration, opacity and styles, with recent history and scheduled Do Not Disturb; critical alerts still appear. Super+V opens searchable clipboard history: restore, pin or delete entries and choose whether text is retained across sessions. Images stay in memory, and copies marked as secret by supported password managers are excluded. Clear saved history also removes pinned entries."),
    LTR_NOOP("The Screens page arranges monitors graphically and sets resolution, refresh rate, rotation, reflection, mirroring, extension and scaling where the driver supports them. Profiles remember connected monitor sets, and an unconfirmed change reverts. Night light uses XRandR gamma to warm the colors on a schedule or permanently; hardware and virtual machine support may vary."),
    LTR_NOOP("Print captures the whole screen, Alt+Print the active window and Shift+Print a selected area. Screenshots are saved as PNG and copied to the clipboard. In Shortcuts you can edit bindings and add commands. Autostart follows XDG entries. The session includes a Polkit authentication agent, configurable keyboard layouts, screen locking through an external locker, idle suspend and logout, restart or shutdown through supported system services."),
    LTR_NOOP("LUVAREK is developed on Essora GNU/Linux but is not restricted to it. Build with Qt 6.4 or later, using Essora's /opt/essora/qt6, system Qt or a custom prefix. X11 is the present architecture; support for native Wayland would require a new compositor and integration work, so no date is promised. Testing, translations, accessibility, efficient operation and community themes are important directions for the project."),
    LTR_NOOP("LUVAREK has its own window manager, session supervisor, panel, application menu, settings service, configuration center, notification daemon and authentication agent. It is not a fork of a larger desktop. The design favors small native components and event-driven updates over constant polling. Optional tools are used for tasks such as compositing, locking and audio rather than reinventing those functions."),
    LTR_NOOP("Window controls include minimize, maximize, fullscreen, keep above, moving windows to another workspace and showing them on every workspace. Right-click the title bar for the window menu. Super+arrow shortcuts move between halves, quarters and maximized states. Set frame width, title bar height, accent and left or right buttons in Config; window placement and resizing respect the monitor and application size hints."),
    LTR_NOOP("Task buttons can show icons alone or names with icons. Windows are grouped by application inside each workspace, with an optional mode that merges pinned launchers and running tasks. Hover over a task for thumbnails; click a thumbnail to activate its window or close it from the preview. Multiple monitors can have their own panels and task lists, while the main panel hosts the system tray."),
    LTR_NOOP("Appearance is not limited to a single theme. Choose independent Qt and GTK themes, fonts, icon and cursor themes, cursor size and menu presets. The Follow GTK3 colors mode derives a Qt palette from GTK colors rather than interpreting all GTK CSS. Luvarek's matching GTK3 themes and Neon-Luvarek / Neon-Marge artwork retain upstream credits. Global themes do not change the ROX wallpaper automatically."),
    LTR_NOOP("The logout dialog has its own identity and confirms power actions in the same window. It can use the current ROX wallpaper, a custom image or the original Luvarek background, with adjustable dimming and soft blur. Screen lock and suspend depend on the installed locker and power services; compatible media applications can inhibit idle locking or suspend during playback."),
};

class ScreenshotView final : public QWidget {
    QPixmap image_;
public:
    explicit ScreenshotView(const QString &file) : image_(file) {
        QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        policy.setHeightForWidth(true); setSizePolicy(policy);
        setMinimumHeight(80);
    }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override {
        return image_.isNull() ? 80 : qMax(80, qRound(qMin(w,900)*double(image_.height())/image_.width()));
    }
    QSize sizeHint() const override { return QSize(480,heightForWidth(480)); }
    void paintEvent(QPaintEvent *) override {
        if(image_.isNull())return;
        const QSize target = image_.size().scaled(QSize(qMin(width(),900),height()),Qt::KeepAspectRatio);
        QPainter p(this);p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap(QRect(QPoint((width()-target.width())/2,(height()-target.height())/2),target),image_);
    }
};

class WindowDiagram final : public QWidget {
public:
    explicit WindowDiagram(bool overview, QWidget *parent = nullptr)
        : QWidget(parent), overview_(overview) {
        setMinimumHeight(116);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAccessibleName(overview ? luvarek::ltr("Overview of windows and desktops")
                                   : luvarek::ltr("Window snapping"));
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto pal = palette();
        const QColor edge = pal.color(QPalette::Mid);
        const QColor base = pal.color(QPalette::Base);
        const QColor fill = pal.color(QPalette::Button);
        const QColor accent = pal.color(QPalette::Highlight);
        auto panel = [&](const QRectF &r) {
            p.setPen(QPen(edge, 1)); p.setBrush(base); p.drawRoundedRect(r, 6, 6);
        };
        auto window = [&](QRectF r, bool active) {
            p.setPen(QPen(active ? accent : edge, 1)); p.setBrush(active ? accent : fill);
            p.drawRoundedRect(r, 3, 3);
            if (r.height() > 12) {
                p.setPen(Qt::NoPen); p.setBrush(active ? pal.color(QPalette::HighlightedText) : pal.color(QPalette::ButtonText));
                p.drawRoundedRect(QRectF(r.left()+5,r.top()+5,qMin(qreal(20),r.width()/2),2.5),1,1);
            }
        };
        if (overview_) {
            const qreal w = qMin(qreal(390), qreal(width()-16));
            if (w < 150) return;
            const QRectF r((width()-w)/2,5,w,104);
            panel(r);
            for (int i=0;i<3;++i) {
                const QRectF d(r.left()+r.width()/2-65+i*45,r.top()+7,40,22);
                panel(d); window(d.adjusted(4,4,-20,-5),i==0); window(d.adjusted(21,7,-4,-3),false);
            }
            window(QRectF(r.left()+8,r.top()+39,(w-24)*.42,57),true);
            window(QRectF(r.left()+16+(w-24)*.42,r.top()+39,(w-24)*.58,26),false);
            window(QRectF(r.left()+16+(w-24)*.42,r.top()+70,(w-24)*.58,26),false);
            p.setPen(Qt::NoPen); p.setBrush(accent); p.drawEllipse(r.topLeft()+QPointF(7,7),4,4);
        } else {
            const qreal gap=10, w=(width()-2*gap-12)/3;
            if(w<25) return;
            for(int i=0;i<3;++i) {
                const QRectF r(6+i*(w+gap),12,w,89); panel(r);
                const auto inner=r.adjusted(5,5,-5,-5);
                if(i==0) {
                    window(QRectF(inner.left(),inner.top(),(inner.width()-4)/2,inner.height()),true);
                    window(QRectF(inner.center().x()+2,inner.top(),(inner.width()-4)/2,inner.height()),false);
                } else if(i==1) {
                    for(int y=0;y<2;++y) for(int x=0;x<2;++x)
                        window(QRectF(inner.left()+x*(inner.width()+4)/2,inner.top()+y*(inner.height()+4)/2,(inner.width()-4)/2,(inner.height()-4)/2),x==0&&y==0);
                } else window(inner,true);
            }
        }
    }
private:
    bool overview_;
};
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    luvarek::setupApplication();
    app.setApplicationName("luvarek-about");
    luvarek::installAppearance(app);
    const auto name = luvarek::ltr("About LUVAREK");
    const auto path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "luvarek/luvarek-menu.svg");
    const QIcon icon = path.isEmpty() ? QIcon(":/luvarek/luvarek-menu.svg") : QIcon(path);
    app.setWindowIcon(icon);
    QWidget window;
    window.setWindowTitle(name);
    auto *layout = new QVBoxLayout(&window);
    layout->setContentsMargins(18, 18, 18, 14);
    layout->setSpacing(12);
    auto *header = new QHBoxLayout;
    auto *logo = new QLabel;
    logo->setPixmap(icon.pixmap(72, 72));
    header->addWidget(logo);
    auto *identity = new QVBoxLayout;
    auto *brand = new QLabel("LUVAREK");
    auto font = brand->font(); font.setPointSize(qMax(14, font.pointSize()+12)); font.setBold(true); brand->setFont(font);
    identity->addWidget(brand);
    identity->addWidget(new QLabel("Desktop Environment · Essora Project"));
    identity->addWidget(new QLabel(luvarek::ltr("Version %1").arg(app.applicationVersion()) + "  ·  Qt " + QString::fromLatin1(qVersion()) + "  ·  X11"));
    header->addLayout(identity, 1); layout->addLayout(header);
    auto *split = new QSplitter(Qt::Horizontal);
    auto *nav = new QListWidget;
    nav->setWordWrap(true); nav->setTextElideMode(Qt::ElideNone);
    nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav->setMinimumWidth(130); nav->setMaximumWidth(260);
    nav->setSpacing(3); nav->setAccessibleName(luvarek::ltr("About LUVAREK"));
    auto *pages = new QStackedWidget;
    split->addWidget(nav); split->addWidget(pages);
    split->setStretchFactor(0,0); split->setStretchFactor(1,1);
    split->setCollapsible(0,false); split->setCollapsible(1,false);
    layout->addWidget(split, 1);
    QObject::connect(nav,&QListWidget::currentRowChanged,pages,&QStackedWidget::setCurrentIndex);
    auto paragraph = [](QVBoxLayout *v, const QString &text, bool heading = false) {
        auto *label = new QLabel(text); label->setTextFormat(Qt::PlainText); label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Minimum);
        if (heading) { auto f = label->font(); f.setBold(true); f.setPointSize(qMax(10,f.pointSize()+3)); label->setFont(f); }
        v->addWidget(label);
    };
    auto screenshot = [&](QVBoxLayout *v, const QString &file) {
        auto *img = new ScreenshotView(QStringLiteral(":/luvarek/about/") + file);
        v->addWidget(img);
    };
    auto page = [&](const QString &title, const QString &iconName) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(iconName),title,nav);
        item->setSizeHint(QSize(150, qMax(50, nav->fontMetrics().height()*3)));
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *content = new QWidget; auto *v = new QVBoxLayout(content);
        v->setContentsMargins(16, 10, 16, 16); v->setSpacing(13);
        scroll->setWidget(content); pages->addWidget(scroll);
        paragraph(v,title,true);
        return v;
    };
    auto detail = [&](QVBoxLayout *v, int i) { paragraph(v,luvarek::ltr(details[i])); };
    auto *v = page(luvarek::ltr("Project overview"),"help-about");
    paragraph(v, luvarek::ltr("An independent desktop environment"), true);
    paragraph(v, luvarek::ltr("LUVAREK began in the early days of Essora as the idea of building our own desktop environment. It remained unpublished because the desktop layer was not complete. The progress of ROX-Filer2-Qt made this release possible: it manages the wallpaper, desktop icons and files as an independent project."));
    detail(v, 0);
    detail(v, 13);
    paragraph(v, luvarek::ltr("Our goal is a modern, lightweight and configurable GNU/Linux desktop, built in C++20, Qt6 and XCB. It is designed for Essora and other distributions, without requiring KDE Frameworks or systemd."));
    paragraph(v, luvarek::ltr("What does LUVAREK mean?"), true);
    paragraph(v, luvarek::ltr("LUVAREK is a coined name, not a historical word. Its seven letters express our philosophy:"));
    paragraph(v, luvarek::ltr("L — Liberty\nU — Unity\nV — Vision\nA — Autonomy\nR — Respect\nE — Exploration\nK — Knowledge"));
    detail(v, 1);
    paragraph(v, "Freedom to Create. Freedom to Explore.");
    screenshot(v, "desktop_main.jpg");
    screenshot(v, "wallpaper_dialog.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Windows"),"preferences-system-windows");
    paragraph(v,luvarek::ltr("Overview of windows and desktops"),true);
    v->addWidget(new WindowDiagram(true));
    detail(v,2);
    paragraph(v,luvarek::ltr("The overview also opens with Super alone or Super+W (Shortcuts page)."));
    paragraph(v,luvarek::ltr("Window snapping"),true);
    v->addWidget(new WindowDiagram(false));
    detail(v,3);
    detail(v,14);
    paragraph(v,luvarek::ltr("Fixed: volume, brightness and media keys (panel) · Super+drag moves or resizes a window · double click on a title maximizes."));
    screenshot(v, "overview.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Panel"),"preferences-desktop-panel");
    paragraph(v,luvarek::ltr("Panel launchers"),true);
    detail(v,4);
    detail(v,15);
    paragraph(v,luvarek::ltr("System tray"),true);
    detail(v,6);
    screenshot(v, "panel_config.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Menu"),"view-app-grid-symbolic");
    paragraph(v,luvarek::ltr("Launcher"),true); detail(v,5);
    screenshot(v, "menu.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Appearance"),"preferences-desktop-theme");
    paragraph(v,luvarek::ltr("Global themes"),true); detail(v,7); detail(v,16); v->addStretch();
    v=page(luvarek::ltr("Desktop"),"user-desktop");
    paragraph(v,luvarek::ltr("Widgets"),true); detail(v,8);
    screenshot(v, "rox.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Notifications"),"preferences-desktop-notification");
    paragraph(v,luvarek::ltr("Clipboard history"),true); detail(v,9); v->addStretch();
    v=page(luvarek::ltr("Screens"),"preferences-desktop-display");
    paragraph(v,luvarek::ltr("Night light"),true); detail(v,10); v->addStretch();
    v=page(luvarek::ltr("Lock & power"),"system-lock-screen");
    paragraph(v,luvarek::ltr("Screenshots"),true); detail(v,11);
    paragraph(v,luvarek::ltr("Logout"),true); detail(v,17);
    screenshot(v, "logout.jpg");
    v->addStretch();
    v=page(luvarek::ltr("Languages and future"),"preferences-desktop-locale");
    paragraph(v,luvarek::ltr("Supported languages"),true);
    paragraph(v,luvarek::ltr("English, Spanish, Portuguese, French, German, Italian, Catalan, Hungarian, Russian, Arabic, Japanese and Chinese. English is the default. Full right-to-left desktop layout for Arabic still needs work."));
    paragraph(v,luvarek::ltr("LUVAREK currently runs on X11. Native Wayland support is not available yet; it is being considered for the future. Our priority is to improve stability, performance, accessibility and customization without losing the simplicity of the desktop."));
    detail(v,12);
    paragraph(v,"GNU GPL-3.0-or-later"); v->addStretch();
    auto *footer = new QHBoxLayout;
    auto *site = new QLabel("<a href=\"https://essora.org\">essora.org</a>"); site->setOpenExternalLinks(true);
    footer->addWidget(site); footer->addStretch();
    footer->addWidget(luvarek::donate::button(&window)); // 0.1.6-dev22
    auto *credits = new QPushButton(luvarek::ltr("Third-party credits and licenses"));
    const auto licensePath = QStandardPaths::locate(QStandardPaths::GenericDataLocation,"luvarek/LICENSES.md");
    credits->setEnabled(!licensePath.isEmpty());
    QObject::connect(credits,&QPushButton::clicked,&window,[licensePath]{QDesktopServices::openUrl(QUrl::fromLocalFile(licensePath));});
    footer->addWidget(credits);
    auto *close = new QPushButton(luvarek::ltr("Close")); QObject::connect(close,&QPushButton::clicked,&window,&QWidget::close);
    footer->addWidget(close); layout->addLayout(footer);
    nav->setCurrentRow(0);
    split->setSizes({205,655});
    const auto screen = QGuiApplication::primaryScreen();
    const auto area = screen ? screen->availableGeometry() : QRect(0,0,900,640);
    window.resize(900,650); luvarek::fitInWorkArea(window,area); window.show();
    if (app.arguments().contains("--self-test")) {
        // Exercise all pages and their labels, including the diagram paint paths.
        if (pages->count()!=10 || nav->count()!=10) return 1;
        for (int i=0;i<pages->count();++i) {
            nav->setCurrentRow(i); app.processEvents();
            if (pages->currentIndex()!=i || pages->currentWidget()->findChildren<QLabel*>().size()<3) return 2;
            window.grab();
        }
        nav->setCurrentRow(0);
        QTimer::singleShot(50,&app,&QCoreApplication::quit);
    }
    return app.exec();
}
