// SPDX-License-Identifier: GPL-3.0-or-later
// dev26: screen lock, idle suspend and keyboard layouts (~/.config/luvarek/session.conf),
// applied by luvarek-settingsd and edited in Config.
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <algorithm>

namespace luvarek
{
struct SessionSettings
{
    bool lock = true;          // lock the screen after `lockMinutes` without input
    int lockMinutes = 10;      // 1..240
    bool lockOnSuspend = true; // through xss-lock and logind/elogind
    QString locker = "auto";   // auto, or a command (it must not fork)
    int suspendOnAC = 0;       // minutes of inactivity before suspending; 0 = never
    int suspendOnBattery = 20; // idem, on battery
    QStringList layouts;       // empty: leave the system's keyboard configuration alone
    QString layoutSwitch = "grp:alt_shift_toggle";
    QString screenshotDir; // empty: XDG Pictures/Screenshots

    static QString path()
    {
        return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
               "/luvarek/session.conf";
    }
    static SessionSettings read()
    {
        SessionSettings s;
        QSettings q(path(), QSettings::IniFormat);
        s.lock = q.value("Lock/Enabled", s.lock).toBool();
        s.lockMinutes = std::clamp(q.value("Lock/Minutes", s.lockMinutes).toInt(), 1, 240);
        s.lockOnSuspend = q.value("Lock/OnSuspend", s.lockOnSuspend).toBool();
        s.locker = q.value("Lock/Command", s.locker).toString().trimmed();
        if (s.locker.isEmpty())
            s.locker = "auto";
        s.suspendOnAC = std::clamp(q.value("Power/SuspendOnAC", s.suspendOnAC).toInt(), 0, 600);
        s.suspendOnBattery =
            std::clamp(q.value("Power/SuspendOnBattery", s.suspendOnBattery).toInt(), 0, 600);
        // Hand-written "Layouts=es,us" is read by QSettings as a list; ours is a string.
        const QVariant layouts = q.value("Keyboard/Layouts");
        s.layouts = layouts.typeId() == QMetaType::QStringList
                        ? layouts.toStringList()
                        : layouts.toString().split(',', Qt::SkipEmptyParts);
        for (auto &l : s.layouts)
            l = l.trimmed();
        s.layouts.removeAll(QString());
        s.layoutSwitch = q.value("Keyboard/Switch", s.layoutSwitch).toString().trimmed();
        s.screenshotDir = q.value("Screenshots/Directory").toString().trimmed();
        return s;
    }
    bool write() const
    {
        QDir().mkpath(QFileInfo(path()).absolutePath());
        QSettings q(path(), QSettings::IniFormat);
        q.setValue("Lock/Enabled", lock);
        q.setValue("Lock/Minutes", lockMinutes);
        q.setValue("Lock/OnSuspend", lockOnSuspend);
        q.setValue("Lock/Command", locker);
        q.setValue("Power/SuspendOnAC", suspendOnAC);
        q.setValue("Power/SuspendOnBattery", suspendOnBattery);
        q.setValue("Keyboard/Layouts", layouts.join(','));
        q.setValue("Keyboard/Switch", layoutSwitch);
        q.setValue("Screenshots/Directory", screenshotDir);
        q.sync();
        return q.status() == QSettings::NoError;
    }
    QString screenshotDirectory() const
    {
        if (!screenshotDir.isEmpty())
            return screenshotDir;
        QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (pictures.isEmpty())
            pictures = QDir::homePath() + "/Pictures";
        return pictures + "/Screenshots";
    }
};
} // namespace luvarek
