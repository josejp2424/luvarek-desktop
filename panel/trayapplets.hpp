// SPDX-License-Identifier: GPL-3.0-or-later
// System tray applets of the panel: volume and battery (dev25; the notification bell
// was removed in dev26), and the on-screen display used by the media keys.
#pragma once
#include <QDateTime>
#include <QFrame>
#include <QList>
#include <QPair>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QToolButton>
#include <functional>

class QCheckBox;
class QPushButton;
class QComboBox;
class QLabel;
class QSlider;
class QVBoxLayout;

namespace luvarek
{

// ---------------------------------------------------------------- audio
// PulseAudio or PipeWire (pipewire-pulse) through pactl, so it works with both
// without linking either. Output is parsed with LC_ALL=C.
class Audio : public QObject
{
    Q_OBJECT
  public:
    static Audio &instance();
    bool available() const
    {
        return ok;
    }
    int volume() const
    {
        return vol;
    }
    bool muted() const
    {
        return mute;
    }
    QString defaultSink() const
    {
        return sink;
    }
    QList<QPair<QString, QString>> sinks() const
    {
        return sinkList; // name, description
    }
    void refresh();
    void setVolume(int percent);
    void change(int delta);
    void toggleMute();
    void setDefaultSink(const QString &name);
    static QString iconName(int volume, bool muted);
    // Parsers, public for tests.
    static int parseVolume(const QString &out);
    static QList<QPair<QString, QString>> parseSinks(const QString &out);
  signals:
    void changed();

  private:
    Audio();
    void run(const QStringList &args, std::function<void(bool, const QString &)> done = {});
    void startSubscribe();
    void flushVolume();
    bool volumeWriting = false;
    quint64 audioRevision = 0;
    QString pactl;
    bool ok = false, mute = false;
    int vol = 0;
    QString sink;
    QList<QPair<QString, QString>> sinkList;
    QProcess subscribe;
    QTimer debounce;
};

// Backlight through brightnessctl (it has the permissions; /sys needs root).
namespace brightness
{
bool available();
int change(int deltaPercent); // new percentage, or -1
} // namespace brightness

// ---------------------------------------------------------------- OSD
class Osd : public QWidget
{
  public:
    static void showLevel(const QString &icon, int percent, bool dimmed = false);

  protected:
    void paintEvent(QPaintEvent *) override;

  private:
    Osd();
    QString iconName;
    int level = 0;
    bool off = false;
    QTimer hideTimer;
};

enum class MediaKey
{
    VolumeUp,
    VolumeDown,
    Mute,
    BrightnessUp,
    BrightnessDown
};
void handleMediaKey(MediaKey key);

// ---------------------------------------------------------------- applets
// dev29: the first of these theme icons, symbolic ones drawn in `fg` (the panel's text).
QIcon trayIcon(const QStringList &names, const QColor &fg);
// Common popup frame of the applets, opened next to its button like the clock.
class AppletPopup : public QFrame
{
  public:
    explicit AppletPopup(QWidget *parent);
    void showNextTo(QWidget *button, bool panelOnTop);
    bool justClosed() const;
    QVBoxLayout *box;

  protected:
    void hideEvent(QHideEvent *) override;

  private:
    QDateTime closedAt;
};

class VolumeApplet : public QToolButton
{
  public:
    explicit VolumeApplet(QWidget *parent = nullptr);
    std::function<bool()> panelOnTop;
    // Command of the mixer to open (Config → Panel); "essora-audio" by default.
    void setMixer(const QString &command);
    QString mixerProgram() const; // resolved executable, empty when none is installed
    void openMixer();

  protected:
    void wheelEvent(QWheelEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;

  private:
    int wheelRemainder = 0;
    QString mixer = "essora-audio";
    QPushButton *mixerButton;
    void sync();
    void openPopup();
    AppletPopup *popup;
    QSlider *slider;
    QToolButton *muteButton;
    QLabel *percent;
    QComboBox *outputs;
    QLabel *outputsLabel;
};

// dev26: keyboard layout ("ES", "US"…). Shown when there are two or more layouts;
// a click selects the next one, a right click lists them.
class KeyboardApplet : public QToolButton
{
  public:
    explicit KeyboardApplet(QWidget *parent = nullptr);
    void setState(const QStringList &layouts, int group);
    std::function<void(int)> select;

  protected:
    void contextMenuEvent(QContextMenuEvent *) override;

  private:
    QStringList layouts;
    int group = 0;
};

class BatteryApplet : public QToolButton
{
    Q_OBJECT
  public:
    explicit BatteryApplet(QWidget *parent = nullptr);
    std::function<bool()> panelOnTop;
    // From UPower (or /sys); state: 1 charging, 2 discharging, 4 full (UPower values).
    struct Status
    {
        bool present = false;
        double percent = 0;
        uint state = 0;
        qint64 timeToEmpty = 0, timeToFull = 0;
    };
    static QString iconName(const Status &s);
    static QString describe(const Status &s);

  private slots:
    void upowerChanged();

  private:
    void readStatus();
    void apply(const Status &s);
    bool upower = false;
    Status last;
    int warned = 101; // lowest level already warned about while discharging
    QTimer poll;
    AppletPopup *popup;
    QLabel *details;
};

} // namespace luvarek
