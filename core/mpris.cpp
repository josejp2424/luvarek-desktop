// SPDX-License-Identifier: GPL-3.0-or-later
#include "mpris.hpp"
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>

namespace luvarek
{
namespace
{
const QString Prefix = QStringLiteral("org.mpris.MediaPlayer2.");
const QString Path = QStringLiteral("/org/mpris/MediaPlayer2");
const QString Root = QStringLiteral("org.mpris.MediaPlayer2");
const QString Player = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString Props = QStringLiteral("org.freedesktop.DBus.Properties");
QVariantMap asMap(const QVariant &v)
{
    if (v.canConvert<QDBusArgument>())
        return qdbus_cast<QVariantMap>(v.value<QDBusArgument>());
    return v.toMap();
}
uint parentOf(uint pid)
{
    QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    // "pid (comm) state ppid …": comm may hold spaces and parentheses, so read after the last ')'.
    const QByteArray line = f.read(1024);
    const auto fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
    return fields.size() > 1 ? fields[1].toUInt() : 0;
}
} // namespace

MprisPlayers::MprisPlayers(QDBusConnection connection, QObject *parent)
    : QObject(parent), bus(connection)
{
    if (!bus.isConnected())
        return;
    bus.connect("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                "NameOwnerChanged", this, SLOT(ownerChanged(QString, QString, QString)));
    bus.connect(QString(), Path, Props, "PropertiesChanged", this,
                SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    const auto names = bus.interface()->registeredServiceNames();
    if (names.isValid())
        for (const auto &name : names.value())
            if (name.startsWith(Prefix))
                add(name);
}

bool MprisPlayers::related(uint a, uint b)
{
    if (!a || !b)
        return false;
    for (int i = 0; i < 6 && b > 1; ++i, b = parentOf(b))
        if (a == b)
            return true;
    return false;
}

std::optional<MediaPlayer> MprisPlayers::forWindow(uint pid, const QStringList &classes) const
{
    std::optional<MediaPlayer> best;
    int bestScore = 0;
    for (const auto &p : byService)
    {
        int score = 0;
        if (pid && p.pid && (p.pid == pid || related(pid, p.pid) || related(p.pid, pid)))
            score = 4;
        else
        {
            QString shortName = p.service.mid(Prefix.size()).section('.', 0, 0).toLower();
            for (const auto &k : classes)
            {
                const QString c = k.toLower();
                if (!c.isEmpty() &&
                    (c == p.desktopEntry.toLower() || c == shortName || c == p.identity.toLower()))
                    score = 2;
            }
        }
        if (!score)
            continue;
        score += p.playing() ? 1 : 0;
        if (score > bestScore)
        {
            bestScore = score;
            best = p;
        }
    }
    return best;
}

void MprisPlayers::add(const QString &service)
{
    MediaPlayer p;
    p.service = service;
    const auto owner = bus.interface()->serviceOwner(service);
    if (owner.isValid())
        ownerToService.insert(owner.value(), service);
    const auto pid = bus.interface()->servicePid(service);
    if (pid.isValid())
        p.pid = pid.value();
    byService.insert(service, p);
    for (const QString &iface : {Root, Player})
    {
        auto msg = QDBusMessage::createMethodCall(service, Path, Props, "GetAll");
        msg << iface;
        auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(msg, 2000), this);
        connect(watch, &QDBusPendingCallWatcher::finished, this,
                [this, service](QDBusPendingCallWatcher *w)
                {
                    w->deleteLater();
                    QDBusPendingReply<QVariantMap> r = *w;
                    auto it = byService.find(service);
                    if (r.isError() || it == byService.end())
                        return;
                    apply(*it, r.value());
                    emit changed();
                });
    }
    emit changed();
}

void MprisPlayers::remove(const QString &service)
{
    if (!byService.remove(service))
        return;
    for (auto it = ownerToService.begin(); it != ownerToService.end();)
        it = it.value() == service ? ownerToService.erase(it) : std::next(it);
    emit changed();
}

void MprisPlayers::apply(MediaPlayer &p, const QVariantMap &v)
{
    auto has = [&](const char *k) { return v.contains(QLatin1String(k)); };
    if (has("Identity"))
        p.identity = v.value("Identity").toString();
    if (has("DesktopEntry"))
        p.desktopEntry = v.value("DesktopEntry").toString();
    if (has("CanRaise"))
        p.canRaise = v.value("CanRaise").toBool();
    if (has("PlaybackStatus"))
        p.status = v.value("PlaybackStatus").toString();
    if (has("CanGoNext"))
        p.canNext = v.value("CanGoNext").toBool();
    if (has("CanGoPrevious"))
        p.canPrevious = v.value("CanGoPrevious").toBool();
    if (has("CanPlay"))
        p.canPlay = v.value("CanPlay").toBool();
    if (has("CanPause"))
        p.canPause = v.value("CanPause").toBool();
    if (has("CanControl"))
        p.canControl = v.value("CanControl").toBool();
    if (has("Metadata"))
    {
        const auto m = asMap(v.value("Metadata"));
        p.title = m.value("xesam:title").toString();
        const auto artists = m.value("xesam:artist");
        p.artist = artists.canConvert<QStringList>() ? artists.toStringList().join(", ")
                                                     : artists.toString();
        p.album = m.value("xesam:album").toString();
    }
}

void MprisPlayers::ownerChanged(const QString &name, const QString &oldOwner,
                                const QString &newOwner)
{
    if (!name.startsWith(Prefix))
        return;
    if (!oldOwner.isEmpty())
        remove(name);
    if (!newOwner.isEmpty())
        add(name);
}

void MprisPlayers::propertiesChanged(const QString &interface, const QVariantMap &values,
                                     const QStringList &invalidated)
{
    Q_UNUSED(invalidated);
    if (!calledFromDBus() || (interface != Player && interface != Root))
        return;
    const QString service = ownerToService.value(message().service());
    auto it = byService.find(service);
    if (it == byService.end())
        return;
    apply(*it, values);
    emit changed();
}

void MprisPlayers::call(const QString &service, const char *method)
{
    if (byService.contains(service))
        bus.asyncCall(
            QDBusMessage::createMethodCall(service, Path, Player, QString::fromLatin1(method)));
}
void MprisPlayers::playPause(const QString &service)
{
    call(service, "PlayPause");
}
void MprisPlayers::next(const QString &service)
{
    call(service, "Next");
}
void MprisPlayers::previous(const QString &service)
{
    call(service, "Previous");
}
} // namespace luvarek
