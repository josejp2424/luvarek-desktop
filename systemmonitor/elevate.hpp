// SPDX-License-Identifier: GPL-3.0-or-later
// Runs a Luvarek helper (luvarek-disk-probe, luvarek-monitor-helper) as root.
// Order: $LUVAREK_ELEVATE or $ESSORA_ELEVATE, pkexec (the Luvarek polkit agent asks),
// Essora's gksu, then sudo -n. Already root: the helper runs directly. pkexec without an
// agent (exit 127) falls back to the next tool; a dismissed dialog (126) does not.
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QProcess;

namespace luvarek::monitor
{
class Elevated : public QObject
{
public:
    using Done = std::function<void(bool ok, int exitCode, const QByteArray &out, const QString &error)>;
    explicit Elevated(QObject *parent = nullptr);
    // helper: executable name next to this program (luvarek::sibling) or absolute path.
    void run(const QString &helper, const QStringList &args, Done done);
    bool busy() const { return process_ != nullptr; }

private:
    QStringList tools_;
    QString helperPath_;
    QStringList args_;
    Done done_;
    QProcess *process_ = nullptr;
    void next();
};
} // namespace luvarek::monitor
