// SPDX-License-Identifier: GPL-3.0-or-later
#include "trayapplets.hpp"
#include "../core/i18n.hpp"
#include "clockpopup.hpp"
#include "core.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace luvarek
{
namespace
{
QIcon firstIcon(const QStringList &names)
{
    for (const auto &n : names)
        if (QIcon::hasThemeIcon(n))
            return QIcon::fromTheme(n);
    return {};
}
// Symbolic (grey, monochrome) icons are drawn in the text colour, as GTK and Plasma
// do; Qt would show them dark grey on a dark panel. Colour icons stay as they are.
QPixmap tinted(const QIcon &icon, int size, qreal dpr, const QColor &fg,
               QIcon::Mode mode = QIcon::Normal)
{
    QPixmap pm = icon.pixmap(QSize(size, size), dpr, mode);
    if (pm.isNull())
        return pm;
    QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int opaque = 0, grey = 0;
    for (int y = 0; y < img.height(); y += 2)
        for (int x = 0; x < img.width(); x += 2)
        {
            const QColor c = QColor::fromRgba(img.pixel(x, y));
            if (c.alpha() < 64)
                continue;
            ++opaque;
            if (c.hsvSaturation() < 40)
                ++grey;
        }
    if (opaque == 0 || grey * 10 < opaque * 9)
        return pm;
    QPainter p(&img);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(img.rect(),
               mode == QIcon::Disabled ? QColor(fg.red(), fg.green(), fg.blue(), 110) : fg);
    p.end();
    QPixmap out = QPixmap::fromImage(img);
    out.setDevicePixelRatio(pm.devicePixelRatio());
    return out;
}
QIcon tintedIcon(const QIcon &icon, const QColor &fg)
{
    if (icon.isNull())
        return icon;
    QIcon out;
    for (const int size : {16, 22, 24, 32, 48})
        for (const qreal dpr : {1.0, 2.0})
            out.addPixmap(tinted(icon, size, dpr, fg));
    return out;
}
QColor faded(const QColor &c, double alpha, const QColor &over)
{
    return QColor::fromRgbF(c.redF() * alpha + over.redF() * (1 - alpha),
                            c.greenF() * alpha + over.greenF() * (1 - alpha),
                            c.blueF() * alpha + over.blueF() * (1 - alpha));
}
QProcessEnvironment cLocale()
{
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    return env;
}
} // namespace

// ---------------------------------------------------------------- audio

Audio &Audio::instance()
{
    static Audio *audio = new Audio; // lives as long as the panel
    return *audio;
}
Audio::Audio()
{
    pactl = QStandardPaths::findExecutable("pactl");
    debounce.setSingleShot(true);
    debounce.setInterval(80);
    connect(&debounce, &QTimer::timeout, this, &Audio::refresh);
    if (pactl.isEmpty())
        return;
    refresh();
    startSubscribe();
}
void Audio::run(const QStringList &args, std::function<void(bool, const QString &)> done)
{
    if (pactl.isEmpty())
    {
        if (done)
            done(false, {});
        return;
    }
    auto *p = new QProcess(this);
    p->setProcessEnvironment(cLocale());
    connect(p, &QProcess::finished, this,
            [p, done](int code, QProcess::ExitStatus status)
            {
                if (done)
                    done(status == QProcess::NormalExit && code == 0,
                         QString::fromUtf8(p->readAllStandardOutput()));
                p->deleteLater();
            });
    connect(p, &QProcess::errorOccurred, this,
            [p, done](QProcess::ProcessError e)
            {
                if (e != QProcess::FailedToStart)
                    return;
                if (done)
                    done(false, {});
                p->deleteLater();
            });
    p->start(pactl, args);
}
void Audio::startSubscribe()
{
    // One long-running "pactl subscribe": every sink/server change refreshes us, so
    // other mixers (pavucontrol, keys handled elsewhere) are reflected at once.
    subscribe.setProcessEnvironment(cLocale());
    connect(&subscribe, &QProcess::readyReadStandardOutput, this,
            [this]
            {
                const auto out = subscribe.readAllStandardOutput();
                if (out.contains("on sink") || out.contains("on server"))
                    debounce.start();
            });
    connect(&subscribe, &QProcess::finished, this,
            [this]
            {
                QTimer::singleShot(3000, this,
                                   [this]
                                   {
                                       subscribe.start(pactl, {"subscribe"});
                                       refresh();
                                   });
            });
    subscribe.start(pactl, {"subscribe"});
}
int Audio::parseVolume(const QString &out)
{
    static const QRegularExpression percent(QStringLiteral("(\\d+)%"));
    const auto m = percent.match(out);
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}
QList<QPair<QString, QString>> Audio::parseSinks(const QString &out)
{
    QList<QPair<QString, QString>> list;
    QString name;
    for (const auto &raw : out.split('\n'))
    {
        const auto line = raw.trimmed();
        if (line.startsWith("Name: "))
            name = line.mid(6).trimmed();
        else if (line.startsWith("Description: ") && !name.isEmpty())
        {
            list.append({name, line.mid(13).trimmed()});
            name.clear();
        }
    }
    return list;
}
void Audio::refresh()
{
    if (volumeWriting)
        return; // refresh after the last write, never overwrite a pending wheel step
    const auto revision = ++audioRevision;
    run({"get-default-sink"}, [this, revision](bool good, const QString &out) {
        if (revision != audioRevision) return;
        if (!good) { const bool was = ok; ok = false; if (was) emit changed(); return; }
        const QString nextSink = out.trimmed();
        run({"get-sink-volume", "@DEFAULT_SINK@"}, [this, revision, nextSink](bool good, const QString &out) {
            if (revision != audioRevision) return;
            const int v = good ? parseVolume(out) : -1;
            run({"get-sink-mute", "@DEFAULT_SINK@"}, [this, revision, nextSink, v](bool good, const QString &out) {
                if (revision != audioRevision) return;
                const bool nextMute = good && out.contains("yes");
                run({"list", "sinks"}, [this, revision, nextSink, v, nextMute](bool good, const QString &out) {
                    if (revision != audioRevision) return;
                    if (good) sinkList = parseSinks(out);
                    sink = nextSink;
                    if (v >= 0) vol = v;
                    mute = nextMute;
                    ok = v >= 0;
                    emit changed();
                });
            });
        });
    });
}
void Audio::setVolume(int percent)
{
    if (!ok) return;
    ++audioRevision;
    vol = std::clamp(percent, 0, 100);
    emit changed();
    if (!volumeWriting) flushVolume();
}
void Audio::flushVolume()
{
    volumeWriting = true;
    const int sent = vol;
    run({"set-sink-volume", "@DEFAULT_SINK@", QString::number(sent) + "%"},
        [this, sent](bool good, const QString &) {
            if (good && sent != vol) { flushVolume(); return; }
            volumeWriting = false;
            debounce.start(); // also recover after an error or external change
        });
}
void Audio::change(int delta)
{
    if (!ok)
        return;
    if (mute && delta > 0)
    {
        ++audioRevision;
        mute = false;
        run({"set-sink-mute", "@DEFAULT_SINK@", "0"}, [this](bool, const QString &) { debounce.start(); });
    }
    setVolume(vol + delta);
}
void Audio::toggleMute()
{
    if (!ok)
        return;
    ++audioRevision;
    mute = !mute;
    emit changed();
    run({"set-sink-mute", "@DEFAULT_SINK@", mute ? "1" : "0"}, [this](bool, const QString &) { debounce.start(); });
}
void Audio::setDefaultSink(const QString &name)
{
    run({"set-default-sink", name}, [this](bool, const QString &) { refresh(); });
}
QString Audio::iconName(int volume, bool muted)
{
    if (muted || volume <= 0)
        return "audio-volume-muted";
    return volume < 34   ? "audio-volume-low"
           : volume < 67 ? "audio-volume-medium"
                         : "audio-volume-high";
}

// ---------------------------------------------------------------- brightness

namespace brightness
{
namespace
{
QString tool()
{
    static const QString path = QStandardPaths::findExecutable("brightnessctl");
    return path;
}
int query(const QStringList &args)
{
    QProcess p;
    p.start(tool(), args);
    if (!p.waitForFinished(1500) || p.exitCode() != 0)
        return -1;
    // Machine format: device,class,current,percent%,max
    const auto fields = QString::fromUtf8(p.readAllStandardOutput()).trimmed().split(',');
    return fields.size() >= 4 ? QString(fields[3]).remove('%').toInt() : -1;
}
} // namespace
bool available()
{
    return !tool().isEmpty() && query({"-m", "--class=backlight", "info"}) >= 0;
}
int change(int delta)
{
    if (tool().isEmpty())
        return -1;
    const int now = query({"-m", "--class=backlight", "info"});
    if (now < 0)
        return -1;
    // Never all the way to 0: a black screen is not "dim".
    const int target = std::clamp(now + delta, 5, 100);
    const int set = query({"-m", "--class=backlight", "set", QString::number(target) + "%"});
    return set >= 0 ? set : target;
}
} // namespace brightness

// ---------------------------------------------------------------- OSD

Osd::Osd()
    : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(280, 64);
    hideTimer.setSingleShot(true);
    hideTimer.setInterval(1500);
    QObject::connect(&hideTimer, &QTimer::timeout, this, &QWidget::hide);
}
void Osd::showLevel(const QString &icon, int percent, bool dimmed)
{
    static Osd *osd = new Osd;
    osd->iconName = icon;
    osd->level = std::clamp(percent, 0, 100);
    osd->off = dimmed;
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (screen)
    {
        const QRect a = screen->availableGeometry();
        osd->move(a.center().x() - osd->width() / 2, a.bottom() - osd->height() - 72);
    }
    osd->update();
    osd->show();
    osd->raise();
    osd->hideTimer.start();
}
void Osd::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(pal.color(QPalette::Mid));
    p.setBrush(pal.color(QPalette::Window));
    p.drawRoundedRect(r, 10, 10);
    const QIcon icon = firstIcon({iconName, iconName + "-symbolic"});
    if (!icon.isNull())
        p.drawPixmap(16, (height() - 32) / 2,
                     tinted(icon, 32, devicePixelRatioF(), pal.color(QPalette::WindowText),
                            off ? QIcon::Disabled : QIcon::Normal));
    const QString text = QString::number(level) + "%";
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    const int textW = QFontMetrics(f).horizontalAdvance("100%");
    const QRect bar(60, height() / 2 - 4, width() - 60 - textW - 28, 8);
    p.setPen(Qt::NoPen);
    p.setBrush(faded(pal.color(QPalette::WindowText), 0.18, pal.color(QPalette::Window)));
    p.drawRoundedRect(bar, 4, 4);
    p.setBrush(off ? faded(pal.color(QPalette::WindowText), 0.45, pal.color(QPalette::Window))
                   : pal.color(QPalette::Highlight));
    p.drawRoundedRect(QRect(bar.x(), bar.y(), bar.width() * level / 100, bar.height()), 4, 4);
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(QRect(bar.right() + 12, 0, textW + 8, height()), Qt::AlignVCenter | Qt::AlignLeft,
               text);
}

void handleMediaKey(MediaKey key)
{
    auto &audio = Audio::instance();
    switch (key)
    {
    case MediaKey::VolumeUp:
    case MediaKey::VolumeDown:
    case MediaKey::Mute:
        if (!audio.available())
            return;
        if (key == MediaKey::Mute)
            audio.toggleMute();
        else
            audio.change(key == MediaKey::VolumeUp ? 5 : -5);
        Osd::showLevel(Audio::iconName(audio.volume(), audio.muted()), audio.volume(),
                       audio.muted());
        return;
    case MediaKey::BrightnessUp:
    case MediaKey::BrightnessDown:
    {
        const int level = brightness::change(key == MediaKey::BrightnessUp ? 5 : -5);
        if (level >= 0)
            Osd::showLevel("display-brightness", level);
        return;
    }
    }
}

// ---------------------------------------------------------------- popup frame

QIcon trayIcon(const QStringList &names, const QColor &fg)
{
    return tintedIcon(firstIcon(names), fg);
}
AppletPopup::AppletPopup(QWidget *parent) : QFrame(parent, Qt::Popup)
{
    setFrameShape(QFrame::StyledPanel);
    box = new QVBoxLayout(this);
    box->setContentsMargins(12, 10, 12, 12);
    box->setSpacing(8);
}
void AppletPopup::showNextTo(QWidget *button, bool panelOnTop)
{
    adjustSize();
    const QRect anchor(button->mapToGlobal(QPoint(0, 0)), button->size());
    QScreen *screen = QGuiApplication::screenAt(anchor.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    setGeometry(ClockPopup::placement(size(), anchor, panelOnTop,
                                      screen ? screen->geometry() : QRect(0, 0, 4096, 4096)));
    show();
    activateWindow();
}
bool AppletPopup::justClosed() const
{
    return closedAt.isValid() && closedAt.msecsTo(QDateTime::currentDateTime()) < 300;
}
void AppletPopup::hideEvent(QHideEvent *e)
{
    closedAt = QDateTime::currentDateTime();
    QFrame::hideEvent(e);
}
namespace
{
QLabel *heading(const QString &text)
{
    auto *l = new QLabel(text);
    QFont f = l->font();
    f.setBold(true);
    l->setFont(f);
    return l;
}
} // namespace

// ---------------------------------------------------------------- volume

VolumeApplet::VolumeApplet(QWidget *parent) : QToolButton(parent)
{
    popup = new AppletPopup(this);
    popup->setFixedWidth(300);
    popup->box->addWidget(heading(luvarek::ltr("Volume")));
    auto *row = new QHBoxLayout;
    muteButton = new QToolButton;
    muteButton->setAutoRaise(true);
    muteButton->setIconSize(QSize(22, 22));
    slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    slider->setPageStep(5);
    percent = new QLabel;
    percent->setMinimumWidth(QFontMetrics(percent->font()).horizontalAdvance("100%") + 4);
    percent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(muteButton);
    row->addWidget(slider, 1);
    row->addWidget(percent);
    popup->box->addLayout(row);
    outputsLabel = new QLabel(luvarek::ltr("Output"));
    outputs = new QComboBox;
    popup->box->addWidget(outputsLabel);
    popup->box->addWidget(outputs);
    mixerButton = new QPushButton;
    connect(mixerButton, &QPushButton::clicked, this,
            [this]
            {
                popup->hide();
                openMixer();
            });
    popup->box->addWidget(mixerButton, 0, Qt::AlignRight);
    setMixer(mixer);
    auto &audio = Audio::instance();
    // Dragging the slider would start one pactl per step: send the latest value
    // every 50 ms at most.
    auto *throttle = new QTimer(this);
    throttle->setSingleShot(true);
    throttle->setInterval(50);
    connect(throttle, &QTimer::timeout, this,
            [this] { Audio::instance().setVolume(slider->value()); });
    connect(slider, &QSlider::valueChanged, this,
            [this, throttle](int v)
            {
                percent->setText(QString::number(v) + "%");
                if (!throttle->isActive())
                    throttle->start();
            });
    connect(muteButton, &QToolButton::clicked, this, [] { Audio::instance().toggleMute(); });
    connect(outputs, &QComboBox::activated, this,
            [this](int i) { Audio::instance().setDefaultSink(outputs->itemData(i).toString()); });
    connect(&audio, &Audio::changed, this, &VolumeApplet::sync);
    QTimer::singleShot(0, this, &VolumeApplet::sync);
}
void VolumeApplet::sync()
{
    auto &audio = Audio::instance();
    setVisible(audio.available());
    // Test hook: where to point xdotool for the wheel test.
    static const bool trace = qEnvironmentVariableIsSet("LUVAREK_PANEL_TRACE");
    if (trace && audio.available())
        QTimer::singleShot(400, this,
                           [this]
                           {
                               const QPoint c = mapToGlobal(rect().center());
                               std::printf("LUVAREK_PANEL_VOLUME_AT %d %d\n", c.x(), c.y());
                               std::fflush(stdout);
                           });
    const QString name = Audio::iconName(audio.volume(), audio.muted());
    const QIcon icon =
        tintedIcon(firstIcon({name, name + "-symbolic"}), palette().color(QPalette::WindowText));
    setIcon(icon);
    setText(icon.isNull() ? (audio.muted() ? QStringLiteral("🔇") : QStringLiteral("🔊")) : QString());
    setToolTip(audio.muted() ? luvarek::ltr("Volume: muted")
                             : luvarek::ltr("Volume: %1%").arg(audio.volume()));
    muteButton->setIcon(icon);
    muteButton->setToolTip(audio.muted() ? luvarek::ltr("Unmute")
                                         : luvarek::ltr("Mute"));
    if (!slider->isSliderDown())
    {
        const QSignalBlocker block(slider);
        slider->setValue(audio.volume());
        percent->setText(QString::number(audio.volume()) + "%");
    }
    outputs->clear();
    for (const auto &[sinkName, description] : audio.sinks())
        outputs->addItem(description, sinkName);
    outputs->setCurrentIndex(std::max(0, outputs->findData(audio.defaultSink())));
    outputs->setVisible(outputs->count() > 1);
    outputsLabel->setVisible(outputs->count() > 1);
}
void VolumeApplet::wheelEvent(QWheelEvent *e)
{
    const int dy = e->angleDelta().y();
    if (!dy && !e->pixelDelta().y()) { e->ignore(); return; }
    auto &audio = Audio::instance();
    // Standard wheel ticks are 120; accumulate fractional ticks from touchpads.
    if (dy) wheelRemainder += dy;
    else wheelRemainder += e->pixelDelta().y() * 3;
    const int steps = wheelRemainder / 120;
    wheelRemainder %= 120;
    if (steps && audio.available()) {
        audio.change(steps * 5);
        Osd::showLevel(Audio::iconName(audio.volume(), audio.muted()), audio.volume(), audio.muted());
    }
    e->accept();
}
void VolumeApplet::mouseReleaseEvent(QMouseEvent *e)
{
    QToolButton::mouseReleaseEvent(e);
    if (!rect().contains(e->position().toPoint()))
        return;
    if (e->button() == Qt::MiddleButton)
        Audio::instance().toggleMute();
    else if (e->button() == Qt::LeftButton)
        openPopup();
}
void VolumeApplet::contextMenuEvent(QContextMenuEvent *e)
{
    // Right click: the mixer (essora-audio by default) and mute, as in other panels.
    QMenu menu(this);
    const QString program = mixerProgram();
    auto *open = menu.addAction(
        firstIcon({"multimedia-volume-control", "audio-card", "preferences-desktop-sound"}),
        luvarek::ltr("Open %1")
            .arg(QFileInfo(program.isEmpty() ? mixer : program).fileName()),
        this, &VolumeApplet::openMixer);
    open->setEnabled(!program.isEmpty());
    if (program.isEmpty())
        open->setToolTip(luvarek::ltr("%1 is not installed").arg(mixer));
    menu.addAction(Audio::instance().muted() ? luvarek::ltr("Unmute")
                                             : luvarek::ltr("Mute"),
                   this, [] { Audio::instance().toggleMute(); });
    menu.addSeparator();
    menu.addAction(
        firstIcon({"configure", "preferences-system"}),
        luvarek::ltr("Choose mixer…"), this,
        [] { QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"}); });
    menu.exec(e->globalPos());
    e->accept();
}
void VolumeApplet::setMixer(const QString &command)
{
    mixer = command.trimmed().isEmpty() ? QStringLiteral("essora-audio") : command.trimmed();
    const QString program = mixerProgram();
    mixerButton->setText(luvarek::ltr("Open %1")
                             .arg(QFileInfo(program.isEmpty() ? mixer : program).fileName()));
    mixerButton->setEnabled(!program.isEmpty());
    mixerButton->setToolTip(program.isEmpty()
                                ? luvarek::ltr("%1 is not installed").arg(mixer)
                                : QString());
}
QString VolumeApplet::mixerProgram() const
{
    // The configured command; if it is the default essora-audio and Essora Audio is
    // not installed, the usual mixers are tried so the button is never dead for nothing.
    const auto args = QProcess::splitCommand(mixer);
    if (!args.isEmpty())
    {
        const QString found = QStandardPaths::findExecutable(args.first());
        if (!found.isEmpty())
            return found;
        if (QFileInfo(args.first()).isExecutable())
            return args.first();
    }
    if (mixer == "essora-audio")
        for (const char *name : {"pavucontrol-qt", "pavucontrol"})
        {
            const QString found = QStandardPaths::findExecutable(name);
            if (!found.isEmpty())
                return found;
        }
    return {};
}
void VolumeApplet::openMixer()
{
    const QString program = mixerProgram();
    if (program.isEmpty())
        return;
    auto args = QProcess::splitCommand(mixer);
    if (!args.isEmpty() &&
        (QStandardPaths::findExecutable(args.first()) == program || args.first() == program))
        args.removeFirst();
    else
        args.clear(); // fallback mixer: no arguments
    QProcess::startDetached(program, args);
}
void VolumeApplet::openPopup()
{
    if (popup->isVisible() || popup->justClosed())
    {
        popup->hide();
        return;
    }
    Audio::instance().refresh();
    popup->showNextTo(this, panelOnTop && panelOnTop());
}

// ---------------------------------------------------------------- keyboard

KeyboardApplet::KeyboardApplet(QWidget *parent) : QToolButton(parent)
{
    hide();
    setToolButtonStyle(Qt::ToolButtonTextOnly);
    QFont f = font();
    f.setBold(true);
    setFont(f);
    connect(this, &QToolButton::clicked, this,
            [this]
            {
                if (select && layouts.size() > 1)
                    select((group + 1) % int(layouts.size()));
            });
}
void KeyboardApplet::setState(const QStringList &newLayouts, int newGroup)
{
    layouts = newLayouts;
    group = std::clamp(newGroup, 0, std::max(0, int(layouts.size()) - 1));
    setVisible(layouts.size() > 1);
    if (layouts.isEmpty())
        return;
    // "latam" -> "LATAM", "us(intl)" -> "US"
    const QString code = layouts.value(group).section('(', 0, 0).trimmed();
    setText(code.toUpper());
    setToolTip(luvarek::ltr("Keyboard: %1 — click for the next layout")
                   .arg(code));
}
void KeyboardApplet::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu menu(this);
    for (int i = 0; i < layouts.size(); ++i)
    {
        auto *a = menu.addAction(layouts[i].toUpper(), this,
                                 [this, i]
                                 {
                                     if (select)
                                         select(i);
                                 });
        a->setCheckable(true);
        a->setChecked(i == group);
    }
    menu.addSeparator();
    menu.addAction(
        firstIcon({"configure", "preferences-desktop-keyboard"}),
        luvarek::ltr("Keyboard layouts…"), this,
        [] { QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "session"}); });
    menu.exec(e->globalPos());
    e->accept();
}

// ---------------------------------------------------------------- battery

BatteryApplet::BatteryApplet(QWidget *parent) : QToolButton(parent)
{
    setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    hide();
    popup = new AppletPopup(this);
    popup->setMinimumWidth(240);
    popup->box->addWidget(heading(luvarek::ltr("Battery")));
    details = new QLabel;
    details->setWordWrap(true);
    popup->box->addWidget(details);
    connect(this, &QToolButton::clicked, this,
            [this]
            {
                if (popup->isVisible() || popup->justClosed())
                {
                    popup->hide();
                    return;
                }
                popup->showNextTo(this, panelOnTop && panelOnTop());
            });
    auto bus = QDBusConnection::systemBus();
    upower = bus.isConnected() && bus.interface() &&
             bus.interface()->isServiceRegistered("org.freedesktop.UPower");
    if (upower)
        bus.connect("org.freedesktop.UPower", "/org/freedesktop/UPower/devices/DisplayDevice",
                    "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                    SLOT(upowerChanged()));
    // UPower signals changes; the timer is only a safety net (and the /sys path).
    poll.setInterval(upower ? 120000 : 60000);
    connect(&poll, &QTimer::timeout, this, &BatteryApplet::readStatus);
    poll.start();
    // Not from the constructor: showing a widget before it has a parent would map
    // it as a stray top-level window.
    QTimer::singleShot(0, this, &BatteryApplet::readStatus);
}
void BatteryApplet::upowerChanged()
{
    readStatus();
}
void BatteryApplet::readStatus()
{
    Status s;
    if (upower)
    {
        QDBusInterface dev("org.freedesktop.UPower",
                           "/org/freedesktop/UPower/devices/DisplayDevice",
                           "org.freedesktop.UPower.Device", QDBusConnection::systemBus());
        if (dev.isValid())
        {
            s.present = dev.property("IsPresent").toBool() && dev.property("Type").toUInt() == 2;
            s.percent = dev.property("Percentage").toDouble();
            s.state = dev.property("State").toUInt();
            s.timeToEmpty = dev.property("TimeToEmpty").toLongLong();
            s.timeToFull = dev.property("TimeToFull").toLongLong();
            apply(s);
            return;
        }
    }
    const QString root =
        qEnvironmentVariable("LUVAREK_POWER_SUPPLY_ROOT", "/sys/class/power_supply");
    for (const auto &d : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        auto read = [&](const char *f)
        {
            QFile file(root + "/" + d + "/" + f);
            return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll().trimmed())
                                                  : QString();
        };
        if (read("type") != "Battery" || read("capacity").isEmpty())
            continue;
        s.present = true;
        s.percent = read("capacity").toDouble();
        const auto status = read("status");
        s.state = status == "Charging" ? 1 : status == "Discharging" ? 2 : status == "Full" ? 4 : 0;
        break;
    }
    apply(s);
}
QString BatteryApplet::iconName(const Status &s)
{
    const bool charging = s.state == 1 || s.state == 4;
    const int level = std::clamp(int(std::lround(s.percent / 10.0)) * 10, 0, 100);
    QStringList names;
    names << QStringLiteral("battery-level-%1%2-symbolic")
                 .arg(level)
                 .arg(charging ? "-charging" : "");
    names << QStringLiteral("battery-%1%2")
                 .arg(level, 3, 10, QChar('0'))
                 .arg(charging ? "-charging" : "");
    const char *legacy = s.percent >= 90   ? "full"
                         : s.percent >= 50 ? "good"
                         : s.percent >= 25 ? "low"
                         : s.percent >= 10 ? "caution"
                                           : "empty";
    names << QStringLiteral("battery-%1%2").arg(legacy).arg(charging ? "-charging" : "")
          << QStringLiteral("battery-%1%2-symbolic").arg(legacy).arg(charging ? "-charging" : "");
    for (const auto &n : names)
        if (QIcon::hasThemeIcon(n))
            return n;
    return names.first();
}
QString BatteryApplet::describe(const Status &s)
{
    auto duration = [](qint64 secs)
    {
        const qint64 h = secs / 3600, m = (secs % 3600) / 60;
        return h > 0 ? QStringLiteral("%1 h %2 min").arg(h).arg(m)
                     : QStringLiteral("%1 min").arg(m);
    };
    QString text = QStringLiteral("%1%").arg(std::lround(s.percent));
    if (s.state == 1)
    {
        text += " · " + luvarek::ltr("charging");
        if (s.timeToFull > 0)
            text +=
                " · " + luvarek::ltr("%1 until full").arg(duration(s.timeToFull));
    }
    else if (s.state == 2)
    {
        text += " · " + luvarek::ltr("on battery");
        if (s.timeToEmpty > 0)
            text += " · " + luvarek::ltr("%1 left").arg(duration(s.timeToEmpty));
    }
    else if (s.state == 4)
        text += " · " + luvarek::ltr("fully charged");
    return text;
}
void BatteryApplet::apply(const Status &s)
{
    last = s;
    setVisible(s.present);
    if (!s.present)
        return;
    setIcon(tintedIcon(QIcon::fromTheme(iconName(s)), palette().color(QPalette::WindowText)));
    setText(QStringLiteral("%1%").arg(std::lround(s.percent)));
    setToolTip(luvarek::ltr("Battery: ") + describe(s));
    details->setText(describe(s));
    // Low-battery warnings while discharging, once per level.
    if (s.state != 2)
        warned = 101;
    else
        for (const int level : {10, 5})
            if (s.percent <= level && warned > level)
            {
                warned = level;
                QDBusInterface notify("org.freedesktop.Notifications",
                                      "/org/freedesktop/Notifications",
                                      "org.freedesktop.Notifications");
                notify.asyncCall(
                    "Notify", QStringLiteral("Luvarek"), uint(0), iconName(s),
                    luvarek::ltr("Battery low"),
                    luvarek::ltr("%1% left. Connect the charger.")
                        .arg(std::lround(s.percent)),
                    QStringList(),
                    QVariantMap{{"urgency", QVariant::fromValue(uchar(level <= 5 ? 2 : 1))}}, -1);
            }
}

} // namespace luvarek
