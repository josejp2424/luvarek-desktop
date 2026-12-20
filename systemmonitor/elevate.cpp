// SPDX-License-Identifier: GPL-3.0-or-later
#include "elevate.hpp"
#include "core.hpp"
#include "i18n.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <unistd.h>

using luvarek::ltr;

namespace luvarek::monitor
{
Elevated::Elevated(QObject *parent) : QObject(parent) {}

void Elevated::run(const QString &helper, const QStringList &args, Done done)
{
    if (process_)
        return;
    helperPath_ = QFileInfo(helper).isAbsolute() ? helper : luvarek::sibling(helper);
    args_ = args;
    done_ = std::move(done);
    tools_.clear();
    if (!QFileInfo(helperPath_).isExecutable())
    {
        done_(false, -1, {}, ltr("%1 was not found").arg(QFileInfo(helperPath_).fileName()));
        return;
    }
    if (geteuid() == 0)
        tools_ << QString(); // run directly
    else
    {
        for (const char *env : {"LUVAREK_ELEVATE", "ESSORA_ELEVATE"})
        {
            QString v = qEnvironmentVariable(env);
            if (!v.isEmpty())
            {
                tools_ << v;
                break;
            }
        }
        tools_ << QStringLiteral("pkexec") << QStringLiteral("gksu") << QStringLiteral("sudo");
    }
    next();
}

void Elevated::next()
{
    while (!tools_.isEmpty())
    {
        QString tool = tools_.takeFirst();
        QString program;
        QStringList argv;
        if (tool.isEmpty())
        {
            program = helperPath_;
            argv = args_;
        }
        else
        {
            program = QFileInfo(tool).isAbsolute() ? tool : QStandardPaths::findExecutable(tool);
            if (program.isEmpty())
                continue;
            QString base = QFileInfo(program).fileName();
            if (base == QLatin1String("gksu") || base == QLatin1String("gksudo"))
                // gksu takes the command as one string; every argument is a validated token.
                argv << (QStringList{helperPath_} + args_).join(' ');
            else
            {
                if (base == QLatin1String("sudo"))
                    argv << QStringLiteral("-n"); // no terminal to ask for a password
                argv << helperPath_ << args_;
            }
        }
        process_ = new QProcess(this);
        const QString used = QFileInfo(program).fileName();
        connect(process_, &QProcess::finished, this,
                [this, used](int code, QProcess::ExitStatus status)
                {
                    auto p = process_;
                    process_ = nullptr;
                    p->deleteLater();
                    QByteArray out = p->readAllStandardOutput();
                    QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
                    // pkexec: 127 = not authorised / no agent, try the next tool.
                    if (used == QLatin1String("pkexec") && code == 127 && !tools_.isEmpty())
                    {
                        next();
                        return;
                    }
                    if (used == QLatin1String("sudo") && code == 1 && out.isEmpty())
                        err = ltr("No gksu, pkexec or sudo available to ask for authorization");
                    done_(status == QProcess::NormalExit && code == 0, code, out, err);
                });
        connect(process_, &QProcess::errorOccurred, this,
                [this](QProcess::ProcessError e)
                {
                    if (e != QProcess::FailedToStart || !process_)
                        return;
                    process_->deleteLater();
                    process_ = nullptr;
                    next();
                });
        process_->start(program, argv);
        return;
    }
    done_(false, -1, {}, ltr("No gksu, pkexec or sudo available to ask for authorization"));
}
} // namespace luvarek::monitor
