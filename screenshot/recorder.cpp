// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from the recording workflow of Essora Screen Recorder, josejp2424 (GPL-3.0).
#include "recorder.hpp"
#include "i18n.hpp"
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QStyle>
#include <QFont>
#include <QTemporaryDir>
#include <QUrl>
#include <QVBoxLayout>
#include <xcb/xcb.h>
#include <xcb/randr.h>
#include <cstdlib>
#include <algorithm>

using luvarek::ltr;

RecorderPage::RecorderPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);
    options = new QWidget(this);
    auto *form = new QFormLayout(options);
    form->setContentsMargins(0, 0, 0, 0);
    monitor = new QComboBox(options);
    auto *refresh = new QPushButton(QIcon::fromTheme("view-refresh"), ltr("Refresh"), options);
    auto *screenRow = new QHBoxLayout;
    screenRow->addWidget(monitor, 1); screenRow->addWidget(refresh);
    form->addRow(ltr("Screen"), screenRow);
    formatBox = new QComboBox(options);
    formatBox->addItems({"MP4", "MKV", "WebM", "AVI"});
    form->addRow(ltr("Output format"), formatBox);
    fps = new QSpinBox(options); fps->setRange(10, 60); fps->setValue(25); fps->setSuffix(" fps");
    quality = new QSpinBox(options); quality->setRange(0, 51); quality->setValue(23);
    quality->setToolTip(ltr("Lower values give higher video quality."));
    form->addRow(ltr("Frame rate"), fps);
    form->addRow(ltr("Video quality (CRF)"), quality);
    delay = new QSpinBox(options); delay->setRange(0, 60); delay->setValue(3); delay->setSuffix(ltr(" seconds"));
    form->addRow(ltr("Capture delay"), delay);
    audio = new QCheckBox(ltr("Record system audio"), options);
    cursor = new QCheckBox(ltr("Record mouse pointer"), options); cursor->setChecked(true);
    form->addRow(audio); form->addRow(cursor);
    auto *folderRow = new QHBoxLayout;
    folder = new QLineEdit(options); folder->setReadOnly(true);
    auto *browse = new QPushButton(QIcon::fromTheme("folder-open"), ltr("Browse"), options);
    folderRow->addWidget(folder, 1); folderRow->addWidget(browse);
    form->addRow(ltr("Output folder"), folderRow);
    filename = new QLineEdit(options); filename->setText("Recording");
    form->addRow(ltr("File name"), filename);
    layout->addWidget(options);
    elapsed = new QLabel("00:00:00", this); elapsed->setAlignment(Qt::AlignCenter);
    QFont font = elapsed->font(); font.setPointSizeF(font.pointSizeF()*1.6); font.setBold(true); elapsed->setFont(font);
    layout->addWidget(elapsed);
    status = new QLabel(this); status->setWordWrap(true); status->setTextFormat(Qt::PlainText); layout->addWidget(status);
    layout->addStretch(1);
    auto *controls = new QHBoxLayout;
    record = new QPushButton(QIcon::fromTheme("media-record"), ltr("Start recording"), this);
    pause = new QPushButton(QIcon::fromTheme("media-playback-pause"), ltr("Pause"), this);
    stopButton = new QPushButton(QIcon::fromTheme("media-playback-stop"), ltr("Stop"), this);
    controls->addWidget(record); controls->addWidget(pause); controls->addWidget(stopButton);
    layout->addLayout(controls);
    auto *files = new QHBoxLayout;
    open = new QPushButton(QIcon::fromTheme("folder-open"), ltr("Open folder"), this);
    play = new QPushButton(QIcon::fromTheme("media-playback-start"), ltr("Play recording"), this);
    files->addWidget(open); files->addWidget(play); layout->addLayout(files);
    narrate = new QPushButton(QIcon::fromTheme("luvarek-narrator"), ltr("Edit narration and subtitles"), this);
    layout->addWidget(narrate);
    connect(narrate, &QPushButton::clicked, this, [this] {
        if (onNarrate && !active() && QFileInfo::exists(lastFile)) onNarrate(lastFile);
    });
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "luvarek", "recorder");
    QString videos = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (videos.isEmpty()) videos = QDir::homePath();
    folder->setText(settings.value("folder", videos + "/Recordings").toString());
    filename->setText(settings.value("filename", "Recording").toString());
    fps->setValue(settings.value("fps", 25).toInt()); quality->setValue(settings.value("quality", 23).toInt());
    delay->setValue(settings.value("delay", 3).toInt());
    audio->setChecked(settings.value("audio", false).toBool()); cursor->setChecked(settings.value("cursor", true).toBool());
    formatBox->setCurrentIndex(std::clamp(settings.value("format", 0).toInt(), 0, 3));
    refreshMonitors();
    connect(refresh, &QPushButton::clicked, this, [this] { refreshMonitors(); });
    connect(browse, &QPushButton::clicked, this, [this] {
        const auto dir = QFileDialog::getExistingDirectory(this, ltr("Output folder"), folder->text());
        if (!dir.isEmpty()) folder->setText(dir);
    });
    connect(record, &QPushButton::clicked, this, [this] { start(); });
    connect(pause, &QPushButton::clicked, this, [this] { pauseResume(); });
    connect(stopButton, &QPushButton::clicked, this, [this] { stop(); });
    connect(open, &QPushButton::clicked, this, [this] {
        const QString dir = lastFile.isEmpty() ? folder->text() : QFileInfo(lastFile).absolutePath();
        if (!QDir().mkpath(dir) || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
            status->setText(ltr("Could not open screenshot folder"));
    });
    connect(play, &QPushButton::clicked, this, [this] {
        if (QFileInfo::exists(lastFile) && !QDesktopServices::openUrl(QUrl::fromLocalFile(lastFile)))
            status->setText(ltr("Could not open recording"));
    });
    tray = new QSystemTrayIcon(QIcon::fromTheme("media-record", QIcon::fromTheme("camera-photo", QApplication::style()->standardIcon(QStyle::SP_MediaPlay))), this);
    auto *menu = new QMenu(this);
    menu->addAction(ltr("Show window"), this, [this] { restoreWindow(); });
    trayPause = menu->addAction(ltr("Pause"), this, [this] { pauseResume(); });
    trayStop = menu->addAction(ltr("Stop"), this, [this] { stop(); });
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) restoreWindow();
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] { readProgress(); });
    connect(&process, &QProcess::readyReadStandardError, this, [this] {
        diagnostics += process.readAllStandardError(); diagnostics = diagnostics.right(8192);
    });
    connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus exitStatus) { finishProcess(code, exitStatus); });
    connect(&process, &QProcess::started, this, [this] { if (state == State::Starting) setState(State::Recording); });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) fail(process.errorString());
    });
    countdown.setInterval(1000);
    connect(&countdown, &QTimer::timeout, this, [this] {
        if (state != State::Countdown) { countdown.stop(); return; }
        if (--remaining <= 0) { countdown.stop(); launchSegment(); }
        else status->setText(ltr("Recording starts in %1 seconds").arg(remaining));
    });
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, this, [this] {
        if (process.state() == QProcess::NotRunning) return;
        forceStopped = true;
        process.kill(); // A stuck encoder must not block the desktop; retain staging files.
    });
    audioTimeout.setSingleShot(true);
    connect(&audioTimeout, &QTimer::timeout, this, [this] {
        if (state == State::Resolving) { fail(ltr("Could not find the system audio source")); audioProbe.kill(); }
    });
    connect(&audioProbe, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus result) {
        audioTimeout.stop();
        if (state != State::Resolving) return;
        const auto sink = QString::fromUtf8(audioProbe.readAllStandardOutput()).trimmed();
        if (code != 0 || result != QProcess::NormalExit || sink.isEmpty() || sink.contains('\n')) {
            fail(ltr("Could not find the system audio source")); return;
        }
        audioSource = sink + ".monitor";
        prepareSegment();
    });
    connect(&audioProbe, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && state == State::Resolving) fail(audioProbe.errorString());
    });
    updateControls();
    if (QGuiApplication::platformName() != "xcb") status->setText(ltr("Recording requires an X11 or XLibre session."));
    else if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) status->setText(ltr("Install FFmpeg to record the screen."));
}

bool RecorderPage::active() const { return state != State::Idle; }
void RecorderPage::preventClose() { status->setText(ltr("Stop the recording before closing.")); restoreWindow(); }
void RecorderPage::restoreWindow() { window()->showNormal(); window()->raise(); window()->activateWindow(); }

QList<RecorderPage::Monitor> RecorderPage::monitors() const
{
    QList<Monitor> list;
    if (QGuiApplication::platformName() != "xcb") return list;
    int screenNumber = 0;
    auto *c = xcb_connect(nullptr, &screenNumber);
    if (!c || xcb_connection_has_error(c)) { if (c) xcb_disconnect(c); return list; }
    auto root = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screenNumber && root.rem; ++i) xcb_screen_next(&root);
    if (!root.rem) { xcb_disconnect(c); return list; }
    const auto *screen = root.data;
    QRect bounds(0, 0, screen->width_in_pixels, screen->height_in_pixels);
    if (auto *g = xcb_get_geometry_reply(c, xcb_get_geometry(c, screen->root), nullptr)) {
        bounds.setSize(QSize(g->width, g->height)); std::free(g);
    }
    list.append(Monitor{ltr("All screens"), bounds});
    if (auto *reply = xcb_randr_get_monitors_reply(c, xcb_randr_get_monitors(c, screen->root, 1), nullptr)) {
        for (auto it = xcb_randr_get_monitors_monitors_iterator(reply); it.rem; xcb_randr_monitor_info_next(&it)) {
            const auto *m = it.data;
            const QRect rect = QRect(m->x, m->y, m->width, m->height).intersected(bounds);
            if (rect.isEmpty()) continue;
            QString name;
            if (auto *atom = xcb_get_atom_name_reply(c, xcb_get_atom_name(c, m->name), nullptr)) {
                name = QString::fromUtf8(xcb_get_atom_name_name(atom), xcb_get_atom_name_name_length(atom)); std::free(atom);
            }
            if (name.isEmpty()) name = ltr("Screen") + QString::number(list.size());
            list.append(Monitor{name, rect});
        }
        std::free(reply);
    }
    xcb_disconnect(c);
    return list;
}
void RecorderPage::refreshMonitors()
{
    const QString previous = monitor->currentText();
    monitor->clear();
    for (const auto &m : monitors()) monitor->addItem(QStringLiteral("%1 — %2 × %3").arg(m.name).arg(m.rect.width()).arg(m.rect.height()), m.rect);
    const int index = monitor->findText(previous);
    if (index >= 0) monitor->setCurrentIndex(index);
}
void RecorderPage::setState(State next)
{
    state = next;
    switch (state) {
    case State::Idle: break;
    case State::Resolving: status->setText(ltr("Preparing recording")); break;
    case State::Countdown: status->setText(ltr("Recording starts in %1 seconds").arg(remaining)); break;
    case State::Starting: status->setText(ltr("Preparing recording")); break;
    case State::Recording: status->setText(ltr("Recording")); break;
    case State::Pausing: status->setText(ltr("Pausing recording")); break;
    case State::Paused: status->setText(ltr("Recording paused")); break;
    case State::Stopping: case State::Finalizing: status->setText(ltr("Saving recording")); break;
    }
    updateControls();
}
void RecorderPage::updateControls()
{
    const bool idle = state == State::Idle;
    options->setEnabled(idle);
    record->setEnabled(idle && QGuiApplication::platformName() == "xcb");
    pause->setEnabled(state == State::Recording || state == State::Paused);
    const bool canStop = state == State::Recording || state == State::Paused || state == State::Countdown || state == State::Resolving;
    stopButton->setEnabled(canStop);
    pause->setText(state == State::Paused ? ltr("Resume") : ltr("Pause"));
    pause->setIcon(QIcon::fromTheme(state == State::Paused ? "media-playback-start" : "media-playback-pause"));
    trayPause->setEnabled(pause->isEnabled()); trayPause->setText(pause->text());
    trayStop->setEnabled(canStop);
    tray->setToolTip(status->text() + " — " + elapsed->text());
    if (idle) tray->hide(); else if (QSystemTrayIcon::isSystemTrayAvailable()) tray->show();
    open->setEnabled(idle); play->setEnabled(idle && QFileInfo::exists(lastFile));
    narrate->setEnabled(idle && QFileInfo::exists(lastFile));
}
void RecorderPage::start()
{
    if (active() || process.state() != QProcess::NotRunning || audioProbe.state() != QProcess::NotRunning) return;
    ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) { status->setText(ltr("Install FFmpeg to record the screen.")); return; }
    display = qEnvironmentVariable("DISPLAY");
    region = monitor->currentData().toRect();
    if (display.isEmpty() || region.width() < 2 || region.height() < 2) { status->setText(ltr("Recording requires an X11 or XLibre session.")); return; }
    // Refresh validity after monitor hotplug; never guess a screen geometry.
    bool found = false;
    for (const auto &m : monitors()) if (m.rect == region) found = true;
    if (!found) { refreshMonitors(); status->setText(ltr("Screen configuration changed. Select the screen again.")); return; }
    format = formatBox->currentText().toLower(); fpsValue = fps->value(); qualityValue = quality->value();
    delayValue = delay->value(); cursorValue = cursor->isChecked(); audioValue = audio->isChecked(); audioSource.clear();
    const QString dir = QDir(folder->text()).absolutePath();
    if (!QDir().mkpath(dir)) { status->setText(ltr("Could not create recording folder")); return; }
    QString base = filename->text().trimmed();
    base.replace('/', '_'); base.replace('\\', '_');
    if (base.isEmpty()) base = "Recording";
    base += "-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    output = QDir(dir).filePath(base + "." + format);
    for (int i = 2; QFileInfo::exists(output); ++i) output = QDir(dir).filePath(base + QStringLiteral("-%1.").arg(i) + format);
    QTemporaryDir temp(QDir(dir).filePath(".luvarek-recording-XXXXXX"));
    if (!temp.isValid()) { status->setText(ltr("Could not create recording folder")); return; }
    temp.setAutoRemove(false); stage = temp.path();
    segments.clear(); segment.clear(); finalTemp.clear(); diagnostics.clear();
    completedUs = segmentUs = 0; finalStop = forceStopped = resuming = false; updateTime();
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "luvarek", "recorder");
    settings.setValue("folder", dir); settings.setValue("filename", filename->text());
    settings.setValue("fps", fpsValue); settings.setValue("quality", qualityValue); settings.setValue("delay", delayValue);
    settings.setValue("format", formatBox->currentIndex()); settings.setValue("audio", audioValue); settings.setValue("cursor", cursorValue);
    if (audioValue) resolveAudio(); else prepareSegment();
}
void RecorderPage::resolveAudio()
{
    const QString pactl = QStandardPaths::findExecutable("pactl");
    if (pactl.isEmpty()) { fail(ltr("Could not find the system audio source")); return; }
    setState(State::Resolving);
    audioProbe.start(pactl, {"get-default-sink"}); audioTimeout.start(4000);
}
void RecorderPage::prepareSegment()
{
    // Minimize rather than hide: the taskbar remains available without a tray.
    remaining = resuming ? 1 : std::max(1, delayValue);
    setState(State::Countdown);
    window()->showMinimized();
    countdown.start();
}
QStringList RecorderPage::captureArguments(const QString &target) const
{
    const QString input = display + QStringLiteral("+%1,%2").arg(region.x()).arg(region.y());
    QStringList args = {"-hide_banner", "-loglevel", "error", "-n", "-stdin", "-nostats", "-progress", "pipe:1",
                        "-thread_queue_size", "256", "-f", "x11grab", "-draw_mouse", cursorValue ? "1" : "0",
                        "-video_size", QStringLiteral("%1x%2").arg(region.width()).arg(region.height()),
                        "-framerate", QString::number(fpsValue), "-i", input};
    if (audioValue) args << "-thread_queue_size" << "512" << "-f" << "pulse" << "-i" << audioSource;
    args << "-map" << "0:v:0";
    if (audioValue) args << "-map" << "1:a:0";
    args << "-vf" << "pad=ceil(iw/2)*2:ceil(ih/2)*2" << "-pix_fmt" << "yuv420p";
    if (format == "webm") {
        args << "-c:v" << "libvpx-vp9" << "-crf" << QString::number(qualityValue) << "-b:v" << "0" << "-deadline" << "realtime" << "-cpu-used" << "6";
        if (audioValue) args << "-c:a" << "libopus" << "-b:a" << "128k";
    } else {
        args << "-c:v" << "libx264" << "-crf" << QString::number(qualityValue) << "-preset" << "veryfast";
        if (audioValue) args << "-c:a" << (format == "avi" ? "libmp3lame" : "aac") << "-b:a" << "128k";
    }
    args << "-f" << "matroska" << target;
    return args;
}
QStringList RecorderPage::finalizeArguments(const QString &target) const
{
    QStringList args = {"-hide_banner", "-loglevel", "error", "-n", "-nostdin", "-f", "concat", "-safe", "1", "-i", QDir(stage).filePath("segments.txt"), "-map", "0:v:0", "-map", "0:a:0?", "-c", "copy"};
    if (format == "mp4") args << "-movflags" << "+faststart";
    args << target;
    return args;
}
void RecorderPage::launchSegment()
{
    segment = QDir(stage).filePath(QStringLiteral("part-%1.mkv").arg(segments.size()+1, 4, 10, QLatin1Char('0')));
    segmentUs = 0; progressBuffer.clear(); diagnostics.clear(); forceStopped = false;
    setState(State::Starting);
    process.start(ffmpeg, captureArguments(segment));
}
void RecorderPage::pauseResume()
{
    if (state == State::Paused) { resuming = true; prepareSegment(); return; }
    if (state != State::Recording) return;
    setState(State::Pausing);
    process.write("q\n"); watchdog.start(15000);
}
void RecorderPage::stop()
{
    if (state == State::Paused) { finalize(); return; }
    if (state == State::Resolving || state == State::Countdown) { cancelPreparation(); return; }
    if (state != State::Recording) return;
    finalStop = true; setState(State::Stopping);
    process.write("q\n"); watchdog.start(15000);
}
void RecorderPage::cancelPreparation()
{
    countdown.stop(); audioTimeout.stop();
    const bool hadSegments = !segments.isEmpty();
    if (state == State::Resolving) { setState(State::Idle); audioProbe.kill(); }
    if (hadSegments) { finalize(); return; }
    if (!stage.isEmpty()) QDir(stage).removeRecursively();
    stage.clear(); setState(State::Idle); restoreWindow(); status->setText(ltr("Capture cancelled"));
}
void RecorderPage::readProgress()
{
    progressBuffer += process.readAllStandardOutput();
    int end = -1;
    while ((end = progressBuffer.indexOf('\n')) >= 0) {
        const auto line = progressBuffer.left(end).trimmed(); progressBuffer.remove(0, end+1);
        if (line.startsWith("out_time_us=")) {
            bool ok = false; const auto value = line.mid(12).toLongLong(&ok);
            if (ok && value >= 0) segmentUs = std::max(segmentUs, value);
        }
    }
    if (progressBuffer.size() > 8192) progressBuffer.clear();
    updateTime();
}
void RecorderPage::updateTime()
{
    const auto seconds = (completedUs+segmentUs)/1000000;
    elapsed->setText(QStringLiteral("%1:%2:%3").arg(seconds/3600, 2, 10, QLatin1Char('0')).arg(seconds/60%60, 2, 10, QLatin1Char('0')).arg(seconds%60, 2, 10, QLatin1Char('0')));
    if (tray) tray->setToolTip(status->text() + " — " + elapsed->text());
}
void RecorderPage::finishProcess(int code, QProcess::ExitStatus exitStatus)
{
    watchdog.stop(); readProgress(); diagnostics += process.readAllStandardError(); diagnostics = diagnostics.right(8192);
    if (state == State::Idle) return;
    if (forceStopped || code != 0 || exitStatus != QProcess::NormalExit) { fail(QString::fromUtf8(diagnostics).trimmed()); return; }
    if (state == State::Finalizing) {
        if (!QFileInfo::exists(finalTemp) || QFileInfo(finalTemp).size() <= 0 || !QFile::rename(finalTemp, output)) { fail(ltr("Could not save the recording")); return; }
        done(); return;
    }
    if ((state != State::Pausing && state != State::Stopping) || QFileInfo(segment).size() <= 0) { fail(ltr("Recording ended unexpectedly")); return; }
    segments.append(QFileInfo(segment).fileName());
    completedUs += segmentUs; segmentUs = 0; updateTime();
    if (state == State::Pausing && !finalStop) { setState(State::Paused); restoreWindow(); }
    else finalize();
}
void RecorderPage::finalize()
{
    if (segments.isEmpty()) { fail(ltr("Could not save the recording")); return; }
    QFile list(QDir(stage).filePath("segments.txt"));
    if (!list.open(QIODevice::WriteOnly | QIODevice::Truncate)) { fail(list.errorString()); return; }
    QByteArray contents;
    for (const auto &name : segments) contents += "file '" + name.toUtf8() + "'\n";
    if (list.write(contents) != contents.size() || !list.flush()) { list.close(); fail(list.errorString()); return; }
    list.close(); finalTemp = QDir(stage).filePath("final." + format);
    diagnostics.clear(); progressBuffer.clear(); forceStopped = false;
    setState(State::Finalizing); restoreWindow();
    process.start(ffmpeg, finalizeArguments(finalTemp));
}
void RecorderPage::done()
{
    lastFile = output;
    if (!stage.isEmpty()) QDir(stage).removeRecursively();
    stage.clear(); setState(State::Idle); restoreWindow();
    status->setText(ltr("Recording saved") + ": " + lastFile);
}
void RecorderPage::fail(const QString &message)
{
    countdown.stop(); watchdog.stop(); audioTimeout.stop();
    QString text = ltr("Recording failed");
    if (!message.isEmpty()) text += ": " + message.left(800);
    if (!stage.isEmpty()) {
        const auto files = QDir(stage).entryInfoList({"*.mkv", "*.mp4", "*.webm", "*.avi"}, QDir::Files);
        if (files.isEmpty()) QDir(stage).removeRecursively();
        else text += "\n" + ltr("Recovery files") + ": " + stage;
    }
    stage.clear(); setState(State::Idle); restoreWindow(); status->setText(text);
}
bool RecorderPage::selfTest() const
{
    return fps->minimum() == 10 && fps->maximum() == 60 && quality->maximum() == 51 && formatBox->count() == 4 && !active() && !pause->isEnabled() && !stopButton->isEnabled();
}
