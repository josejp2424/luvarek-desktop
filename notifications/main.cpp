// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "core.hpp"
#include "notifypopup.hpp"
#include <QCursor>
#include <QFileInfo>
#include <QUrl>
#include <QApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusVariant>
#include <QFrame>
#include <QFont>
#include <QHash>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantMap>
#include <algorithm>
#include <csignal>
#include <functional>
#include <cstdio>

namespace {
volatile std::sig_atomic_t stopping = 0;
void signalHandler(int) { stopping = 1; }
class NotificationService final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    struct Item { luvarek::NotifyPopup *popup; QTimer *timer; int timeout; };
    QHash<uint, Item> items_;
    QList<uint> order_;
    uint next_ = 0;
public:
    // dev25: history for the panel's notification applet (memory only: it is gone
    // after logout) and Do Not Disturb, stored in notifications.conf.
    struct Entry { uint id; QString app, icon, summary, body; qint64 time; int urgency; };
    QList<Entry> history_;
    std::function<void()> historyChanged;
    static QString settingsPath() {
        return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek/notifications.conf";
    }
        bool doNotDisturb() const { return luvarek::NotifySettings::read().doNotDisturb; }
    // dev29: manual or by the clock.
    bool quiet() const { return luvarek::NotifySettings::read().quiet(QTime::currentTime()); }
    ~NotificationService() override { for (auto item : items_) delete item.popup; }
public slots:
    QStringList GetCapabilities() const { return {"body", "actions"}; }
    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion) const {
        vendor = "Essora Project"; version = "0.1.4-1"; specVersion = "1.2"; return "Luvarek Notifications";
    }
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int expireTimeout) {
        uint id = replacesId;
        if (id && items_.contains(id)) erase(id);
        else if (!id || !std::any_of(history_.cbegin(), history_.cend(), [id](const Entry &e) { return e.id == id; }))
            { do { id = ++next_; } while (!id || items_.contains(id)); }
        auto urgencyHint = hints.value("urgency");
        if (urgencyHint.canConvert<QDBusVariant>()) urgencyHint = urgencyHint.value<QDBusVariant>().variant();
        const int urgency = int(urgencyHint.toUInt());
        // A replaced notification updates its history entry instead of adding one.
        history_.erase(std::remove_if(history_.begin(), history_.end(), [id](const Entry &e) { return e.id == id; }), history_.end());
        history_.prepend({id, appName.left(100), appIcon.contains('/') ? QString() : appIcon.left(100),
                          summary.left(200), body.left(600), QDateTime::currentSecsSinceEpoch(), urgency});
        while (history_.size() > 50) history_.removeLast();
        if (historyChanged) historyChanged();
        // Do Not Disturb: keep it in the history, show no popup, except critical ones.
                if (quiet() && urgency != 2) {
            QTimer::singleShot(0, this, [this, id] { emit NotificationClosed(id, 1); });
            return id;
        }
        // dev26: xfce4-notifyd style. Theme, corner, monitor, duration and opacity come
        // from notifications.conf (Config → Notifications) and apply to the next bubble.
        const auto settings = luvarek::NotifySettings::read();
        while (order_.size() >= 5) close(order_.front(), 1);
        QIcon icon;
        if (!appIcon.isEmpty()) {
            const QString local = appIcon.startsWith("file://") ? QUrl(appIcon).toLocalFile() : appIcon;
            if (local.startsWith('/')) { if (QFileInfo(local).isFile()) icon = QIcon(local); }
            else icon = QIcon::fromTheme(appIcon);
        }
        if (icon.isNull()) {
            auto desktop = hints.value("desktop-entry");
            if (desktop.canConvert<QDBusVariant>()) desktop = desktop.value<QDBusVariant>().variant();
            if (!desktop.toString().isEmpty()) icon = QIcon::fromTheme(desktop.toString());
        }
        QList<QPair<QString, QString>> buttons;
        bool hasDefault = false;
        for (qsizetype i = 0; i + 1 < actions.size(); i += 2) {
            if (actions.at(i) == "default") { hasDefault = true; continue; }
            if (buttons.size() < 3) buttons.append({actions.at(i), actions.at(i + 1).left(40)});
        }
        const auto theme = luvarek::notifyTheme(settings.theme, QApplication::palette());
        auto *popup = new luvarek::NotifyPopup(theme, appName.left(100), icon, summary.left(200), body.left(600),
                                               buttons, nullptr, luvarek::NotifyPopup::windowFlags());
        popup->setWindowOpacity((settings.theme == "smoke" ? std::min(settings.opacity, 90) : settings.opacity) / 100.0);
        auto *timer = new QTimer(popup); timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this, id] { close(id, 1); });
        connect(popup, &luvarek::NotifyPopup::dismissed, this, [this, id] { close(id, 2); });
        connect(popup, &luvarek::NotifyPopup::activated, this, [this, id, hasDefault] {
            if (hasDefault) emit ActionInvoked(id, QStringLiteral("default"));
            close(id, 2);
        });
        connect(popup, &luvarek::NotifyPopup::actionInvoked, this, [this, id](const QString &key) {
            emit ActionInvoked(id, key); close(id, 2);
        });
        // The pointer over a bubble stops its countdown, as in xfce4-notifyd.
        connect(popup, &luvarek::NotifyPopup::hovered, this, [this, id](bool inside) {
            if (!items_.contains(id)) return;
            const auto &item = items_[id];
            if (item.timeout <= 0) return;
            if (inside) item.timer->stop(); else item.timer->start(std::max(1500, item.timeout / 2));
        });
        // App-requested duration wins; -1 means "server default" (the user's choice);
        // 0 and critical notifications stay until closed.
        int timeout = expireTimeout > 0 ? expireTimeout : expireTimeout == 0 ? 0 : urgency == 2 ? 0 : settings.timeout * 1000;
        items_.insert(id, {popup, timer, timeout}); order_.append(id);
        if (timeout > 0) timer->start(timeout);
        popup->adjustSize(); reposition(); popup->show(); return id;
    }
    void CloseNotification(uint id) { close(id, 3); }
signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
private:
    void erase(uint id) {
        auto item = items_.take(id); order_.removeAll(id);
        item.timer->stop(); item.popup->hide(); item.popup->deleteLater();
    }
    void close(uint id, uint reason) {
        if (!items_.contains(id)) return;
        erase(id); emit NotificationClosed(id, reason); reposition();
    }
    void reposition() {
        const auto settings = luvarek::NotifySettings::read();
        const QScreen *screen = settings.showOn == "pointer" ? QGuiApplication::screenAt(QCursor::pos()) : nullptr;
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (!screen) return;
        const QRect area = screen->availableGeometry(); // without the panel's strut
        const bool right = settings.position.endsWith("right"), bottom = settings.position.startsWith("bottom");
        constexpr int margin = 12, gap = 8;
        int y = bottom ? area.bottom() - margin + 1 : area.top() + margin;
        for (auto id : order_) {
            auto *popup = items_.value(id).popup;
            const int x = right ? area.right() - popup->width() - margin + 1 : area.left() + margin;
            if (bottom) { y -= popup->height(); popup->move(x, y); y -= gap; }
            else { popup->move(x, y); y += popup->height() + gap; }
        }
        // Never stack off the screen: drop the oldest.
        if ((bottom ? y < area.top() : y > area.bottom()) && order_.size() > 1) close(order_.front(), 1);
    }
};
// org.luvarek.NotificationHistory, read by the panel's notification applet.
class NotificationHistory final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.luvarek.NotificationHistory")
    NotificationService &service_;
public:
    explicit NotificationHistory(NotificationService &service) : service_(service) {
        service_.historyChanged = [this] { emit Changed(); };
    }
public slots:
    // Newest first: [{id, app, icon, summary, body, time (Unix seconds), urgency}]
    QString History() const {
        QJsonArray list;
        for (const auto &e : service_.history_)
            list.append(QJsonObject{{"id", qint64(e.id)}, {"app", e.app}, {"icon", e.icon}, {"summary", e.summary},
                                    {"body", e.body}, {"time", e.time}, {"urgency", e.urgency}});
        return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
    }
    void Clear() { service_.history_.clear(); emit Changed(); }
    bool DoNotDisturb() const { return service_.doNotDisturb(); }
        // dev29: "HH:mm" while the schedule keeps it quiet (when it ends), else empty.
    QString QuietUntil() const {
        const auto n = luvarek::NotifySettings::read();
        return n.inSchedule(QTime::currentTime()) ? n.quietTo.toString("HH:mm") : QString();
    }
    void SetDoNotDisturb(bool on) {
        QSettings s(NotificationService::settingsPath(), QSettings::IniFormat);
        s.setValue("Notifications/DoNotDisturb", on); s.sync(); emit Changed();
    }
signals:
    void Changed();
};
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv); app.setQuitOnLastWindowClosed(false);
    luvarek::setupApplication(); luvarek::installAppearance(app);
    NotificationService service;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerObject("/org/freedesktop/Notifications", &service,
                     QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals) ||
        !bus.registerService("org.freedesktop.Notifications")) {
        std::fprintf(stderr, "Luvarek Notifications: %s\n", qPrintable(bus.lastError().message())); return 2;
    }
    NotificationHistory history(service);
    if (!bus.registerObject("/org/luvarek/NotificationHistory", &history,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals))
        std::fprintf(stderr, "Luvarek Notifications: no history interface: %s\n", qPrintable(bus.lastError().message()));
    std::signal(SIGTERM, signalHandler); std::signal(SIGINT, signalHandler);
    QTimer timer; QObject::connect(&timer, &QTimer::timeout, &app, [&] { if (stopping) app.quit(); }); timer.start(250);
    return app.exec();
}
#include "main.moc"
