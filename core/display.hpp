// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: screens. Read with XRandR (xcb), changed with the xrandr command, which already
// knows how to hand CRTCs out; one profile per set of connected screens.
#pragma once
#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTime>
#include <optional>

class QSocketNotifier;
class QTimer;
struct xcb_connection_t;

namespace luvarek::display
{
struct Mode
{
    int width = 0, height = 0;
    double refresh = 0; // Hz, 0 when the server does not say (virtual screens)
    bool operator==(const Mode &o) const
    {
        return width == o.width && height == o.height && qAbs(refresh - o.refresh) < 0.05;
    }
    bool sameSize(const Mode &o) const
    {
        return width == o.width && height == o.height;
    }
    QString text() const;
};

// "normal", "left" (90° counter-clockwise), "inverted", "right" (90° clockwise): xrandr's words.
inline const QStringList &rotations()
{
    static const QStringList r{"normal", "left", "inverted", "right"};
    return r;
}
// dev28-fix1: "normal", "x" (mirror left-right), "y" (upside-down mirror), "xy".
inline const QStringList &reflections()
{
    static const QStringList r{"normal", "x", "y", "xy"};
    return r;
}

struct Output
{
    QString name;  // connector: HDMI-1, eDP-1…
    QString id;    // EDID hash, so a monitor keeps its settings on another connector
    QString label; // monitor name from the EDID, or the connector
    bool connected = false, enabled = false, primary = false;
    QList<Mode> modes; // largest first
    Mode preferred, current;
    int x = 0, y = 0;
    QString rotation = "normal";
    int widthMM = 0, heightMM = 0;
    // dev28-fix1:
    QString reflect = "normal";
    // Shows the same as this other output (xrandr --same-as). Its position follows it.
    QString mirrorOf;
    // Mirroring a screen of another size: the picture is scaled to fit (--scale-from).
    QSize scaleFrom;
    // "Size on this screen", percent; 0 = as the global scale (sharp). With the global
    // scale G it becomes the xrandr scale factor G/size: 200 % global and 100 % here
    // draws twice as large and halves it, so things look the same size on every screen.
    int size = 0;
    double scale = 1.0; // xrandr --scale factor in effect (both axes)
    // Size on the desktop, after rotation and scaling.
    QSize logicalSize() const;
    QString key() const
    {
        return id.isEmpty() ? name : id;
    }
};
using Layout = QList<Output>;

// Current state from the X server ($DISPLAY). Empty with error set when RandR is missing.
Layout query(QString *error = nullptr);
// Identifies the set of connected screens: the same monitors give the same key.
QString profileKey(const Layout &);
// Arguments for xrandr that turn `current` into `wanted` (pure, tested).
QStringList xrandrArguments(const Layout &wanted, const Layout &current);
// Same screens, modes, positions, rotation and primary.
bool sameSetup(const Layout &a, const Layout &b);
bool apply(const Layout &wanted, QString *error = nullptr);

// Positions: move everything so the top-left screen is at 0,0; mirrors follow their screen.
Layout normalized(Layout);
// dev28-fix1: the xrandr factor for a "size on this screen" with the global scale.
double scaleFor(int sizePercent, int globalPercent);
// Sets every output's `scale` from its `size` and the global scale.
Layout withScales(Layout, int globalPercent);
// "Mirror all": every connected screen shows the primary. A size they all offer when
// there is one (sharp), else each at its own preferred mode scaled to fit.
Layout mirroredAll(const Layout &);
// "Extend all": every connected screen on, side by side from the primary, no mirrors.
Layout extendedAll(const Layout &);
// "Automatic" for one output: on, preferred mode, no rotation, reflection or scaling.
void automatic(Output &);
// Connected screens that are off are switched on at their preferred mode, to the right of
// the others ("extend") or at 0,0 with the size of the primary ("mirror").
Layout withNewScreens(const Layout &current, const QString &policy);
// The primary screen, or the first enabled one.
int primaryIndex(const Layout &);

QJsonArray toJson(const Layout &);
Layout fromJson(const QJsonArray &);
QString profilesPath(); // ~/.config/luvarek/displays.json
std::optional<Layout> loadProfile(const QString &key);
bool saveProfile(const QString &key, const Layout &, QString *error = nullptr);
// A saved profile fitted onto what is connected now (connectors may have changed).
Layout fitProfile(const Layout &profile, const Layout &current);

// Desktop.conf [Display]: Scale (percent, 100-200), NewScreens (extend|mirror|none).
int scalePercent();
QString newScreenPolicy();
// Applies the saved profile for what is connected now, or the new-screen policy.
// Returns what it did, for logs; empty when nothing had to change.
QString applyForCurrent(QString *error = nullptr);
// Xft.dpi for the scale, merged with xrdb (programs started afterwards use it).
bool applyScale(int percent, QString *error = nullptr);

// dev29: night light. Colour temperature in kelvin, 6500 = neutral (no change).
struct NightLight
{
    bool enabled = false;
    QString mode = "schedule"; // "schedule" or "always"
    int temperature = 4000;    // 2500 (very warm) … 6000
    QTime from{20, 0}, to{7, 0};
    int transition = 30; // minutes to fade in after `from` and out before `to`
    static NightLight read(); // desktop.conf [NightLight]
    bool write() const;
};
// The temperature for this moment (6500 when off or by day), with the fades.
int nightTemperature(const NightLight &, const QTime &now);
// Red, green and blue factors (0–1) for a temperature; 6500 K gives 1, 1, 1.
QList<double> temperatureRgb(int kelvin);
// Sets the gamma ramps of every active CRTC; 6500 restores neutral colours.
bool setTemperature(int kelvin, QString *error = nullptr);

// Tells when screens are connected or disconnected (RandR output changes), debounced.
class Watcher : public QObject
{
    Q_OBJECT
  public:
    explicit Watcher(QObject *parent = nullptr);
    ~Watcher() override;
    bool ok() const
    {
        return conn != nullptr;
    }
  signals:
    void screensChanged();

  private:
    xcb_connection_t *conn = nullptr;
    int firstEvent = -1;
    QSocketNotifier *notifier = nullptr;
    QTimer *debounce = nullptr;
    void read();
};
} // namespace luvarek::display
