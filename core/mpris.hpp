// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: media players that speak MPRIS (VLC, mpv with its plugin, Firefox, Chromium,
// Spotify, Rhythmbox…), for the playback controls in the taskbar preview. Everything is
// asynchronous: a player that hangs never blocks the panel.
#pragma once
#include <QDBusConnection>
#include <QDBusContext>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <optional>

namespace luvarek
{
struct MediaPlayer
{
    QString service; // org.mpris.MediaPlayer2.vlc
    QString identity, desktopEntry;
    uint pid = 0;
    QString status = "Stopped"; // Playing, Paused, Stopped
    QString title, artist, album;
    bool canNext = false, canPrevious = false, canPlay = false, canPause = false, canControl = true,
         canRaise = false;
    bool playing() const
    {
        return status == QLatin1String("Playing");
    }
};

class MprisPlayers : public QObject, protected QDBusContext
{
    Q_OBJECT
  public:
    explicit MprisPlayers(QDBusConnection bus = QDBusConnection::sessionBus(),
                          QObject *parent = nullptr);
    QList<MediaPlayer> players() const
    {
        return byService.values();
    }
    // The player of a window: the same process or one related to it (parent or child),
    // else one whose desktop entry or name is one of the window's class names. A playing
    // one wins over a paused one.
    std::optional<MediaPlayer> forWindow(uint pid, const QStringList &classes) const;
    void playPause(const QString &service);
    void next(const QString &service);
    void previous(const QString &service);
    // For tests and the matching rules: is `a` an ancestor of `b` (or the same), through
    // /proc, at most a few levels up?
    static bool related(uint a, uint b);

  signals:
    void changed();

  private slots:
    void ownerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void propertiesChanged(const QString &interface, const QVariantMap &changed,
                           const QStringList &invalidated);

  private:
    QDBusConnection bus;
    QHash<QString, MediaPlayer> byService;
    QHash<QString, QString> ownerToService; // unique name → org.mpris.MediaPlayer2.*
    void add(const QString &service);
    void remove(const QString &service);
    void apply(MediaPlayer &p, const QVariantMap &values);
    void call(const QString &service, const char *method);
};
} // namespace luvarek
