// SPDX-License-Identifier: GPL-3.0-or-later
// Native Qt6 recorder, inspired by Essora Screen Recorder (josejp2424).
#pragma once
#include <QWidget>
#include <QProcess>
#include <QRect>
#include <QTimer>
#include <QStringList>
#include <QList>
#include <functional>

class QComboBox;
class QSpinBox;
class QCheckBox;
class QLineEdit;
class QLabel;
class QPushButton;
class QSystemTrayIcon;
class QAction;

class RecorderPage final : public QWidget
{
public:
    explicit RecorderPage(QWidget *parent = nullptr);
    bool active() const;
    bool selfTest() const;
    void preventClose();
    std::function<void(const QString &)> onNarrate;
private:
    enum class State { Idle, Resolving, Countdown, Starting, Recording, Pausing, Paused, Stopping, Finalizing };
    struct Monitor { QString name; QRect rect; };
    QList<Monitor> monitors() const;
    void refreshMonitors();
    void updateControls();
    void start();
    void prepareSegment();
    void launchSegment();
    void pauseResume();
    void stop();
    void finishProcess(int code, QProcess::ExitStatus exitStatus);
    void finalize();
    void fail(const QString &message);
    void done();
    void cancelPreparation();
    void restoreWindow();
    void readProgress();
    void updateTime();
    QStringList captureArguments(const QString &target) const;
    QStringList finalizeArguments(const QString &target) const;
    void resolveAudio();
    void setState(State next);
    QProcess process, audioProbe;
    QTimer countdown, watchdog, audioTimeout;
    State state = State::Idle;
    bool forceStopped = false;
    bool finalStop = false;
    bool resuming = false;
    int remaining = 0;
    qint64 completedUs = 0, segmentUs = 0;
    QByteArray progressBuffer, diagnostics;
    QString ffmpeg, display, audioSource, stage, output, segment, finalTemp, format, lastFile;
    QStringList segments;
    QRect region;
    int fpsValue = 25, qualityValue = 23, delayValue = 0;
    bool cursorValue = true, audioValue = false;
    QComboBox *monitor = nullptr, *formatBox = nullptr;
    QSpinBox *fps = nullptr, *quality = nullptr, *delay = nullptr;
    QCheckBox *audio = nullptr, *cursor = nullptr;
    QLineEdit *folder = nullptr, *filename = nullptr;
    QWidget *options = nullptr;
    QLabel *status = nullptr, *elapsed = nullptr;
    QPushButton *record = nullptr, *pause = nullptr, *stopButton = nullptr, *open = nullptr, *play = nullptr, *narrate = nullptr;
    QSystemTrayIcon *tray = nullptr;
    QAction *trayPause = nullptr, *trayStop = nullptr;
};
