// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: MPRIS players, against a fake player on a private session bus (dbus-run-session).
#include "mpris.hpp"
#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>
#include <iostream>
#include <unistd.h>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

class FakePlayer : public QObject
{
    Q_OBJECT
  public:
    QString status = "Paused";
    int nexts = 0;
    QDBusConnection *bus = nullptr;
    void changedStatus()
    {
        auto m = QDBusMessage::createSignal("/org/mpris/MediaPlayer2",
                                            "org.freedesktop.DBus.Properties", "PropertiesChanged");
        m << QString("org.mpris.MediaPlayer2.Player") << QVariantMap{{"PlaybackStatus", status}}
          << QStringList();
        bus->send(m);
    }
};
class RootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(bool CanRaise READ canRaise)
  public:
    explicit RootAdaptor(QObject *parent) : QDBusAbstractAdaptor(parent) {}
    QString identity() const
    {
        return "Luvarek Test Player";
    }
    QString desktopEntry() const
    {
        return "luvarek-test-player";
    }
    bool canRaise() const
    {
        return false;
    }
};
class PlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(bool CanGoNext READ yes)
    Q_PROPERTY(bool CanGoPrevious READ no)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanControl READ yes)
  public:
    FakePlayer *p;
    PlayerAdaptor(FakePlayer *player) : QDBusAbstractAdaptor(player), p(player) {}
    QString playbackStatus() const
    {
        return p->status;
    }
    QVariantMap metadata() const
    {
        return {{"xesam:title", "Canción de prueba"},
                {"xesam:artist", QStringList{"Artista Uno", "Artista Dos"}},
                {"xesam:album", "Disco"}};
    }
    bool yes() const
    {
        return true;
    }
    bool no() const
    {
        return false;
    }
  public slots:
    void PlayPause()
    {
        p->status = p->status == "Playing" ? "Paused" : "Playing";
        p->changedStatus();
    }
    void Next()
    {
        ++p->nexts;
    }
    void Previous() {}
};

bool waitFor(const std::function<bool()> &done, int ms = 3000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    CHECK(QDBusConnection::sessionBus().isConnected()); // run under dbus-run-session
    luvarek::MprisPlayers players;
    CHECK(players.players().isEmpty());
    // Its own connection, as a separate program would have.
    QDBusConnection playerBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "fake");
    FakePlayer fake;
    fake.bus = &playerBus;
    new RootAdaptor(&fake);
    new PlayerAdaptor(&fake);
    CHECK(playerBus.registerObject("/org/mpris/MediaPlayer2", &fake));
    CHECK(playerBus.registerService("org.mpris.MediaPlayer2.luvarektest.instance42"));
    const QString service = "org.mpris.MediaPlayer2.luvarektest.instance42";

    // Found, with its properties read asynchronously.
    CHECK(
        waitFor([&] { return !players.players().isEmpty() && players.players()[0].title.size(); }));
    auto p = players.players().first();
    CHECK(p.service == service && p.identity == "Luvarek Test Player");
    CHECK(p.title == "Canción de prueba" && p.artist == "Artista Uno, Artista Dos" &&
          p.album == "Disco");
    CHECK(p.status == "Paused" && p.canNext && !p.canPrevious && p.canPause);
    CHECK(p.pid == QCoreApplication::applicationPid());

    // Matching a window: by process, by desktop entry, by the service name; not otherwise.
    const uint me = uint(QCoreApplication::applicationPid());
    CHECK(players.forWindow(me, {}).has_value());
    CHECK(players.forWindow(0, {"Luvarek-Test-Player"}).has_value());
    CHECK(players.forWindow(0, {"luvarektest"}).has_value());
    CHECK(!players.forWindow(0, {"xterm", "XTerm"}).has_value());
    CHECK(!players.forWindow(1, {}).has_value() || me == 1);
    CHECK(luvarek::MprisPlayers::related(uint(getppid()), me)); // dbus-run-session started us
    CHECK(!luvarek::MprisPlayers::related(me, uint(getppid())));

    // Controls, and the change coming back as a signal.
    players.playPause(service);
    CHECK(waitFor([&] { return players.forWindow(me, {})->playing(); }));
    players.next(service);
    CHECK(waitFor([&] { return fake.nexts == 1; }));
    players.playPause(service);
    CHECK(waitFor([&] { return !players.forWindow(me, {})->playing(); }));

    // Gone when the player quits.
    playerBus.unregisterService(service);
    CHECK(waitFor([&] { return players.players().isEmpty(); }));
    std::cout << "PASS: MPRIS players\n";
    return 0;
}
#include "mpris-smoke.moc"
