// SPDX-License-Identifier: GPL-3.0-or-later
#include "notificationlist.hpp"
#include "../core/i18n.hpp"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDateTime>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace luvarek
{
namespace
{
const char *Service = "org.freedesktop.Notifications";
const char *Path = "/org/luvarek/NotificationHistory";
const char *Interface = "org.luvarek.NotificationHistory";
QString ago(qint64 time)
{
    const qint64 s = QDateTime::currentSecsSinceEpoch() - time;
    if (s < 60)
        return luvarek::ltr("now");
    if (s < 3600)
        return luvarek::ltr("%1 min").arg(s / 60);
    if (s < 86400)
        return QDateTime::fromSecsSinceEpoch(time).toString("HH:mm");
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(time).date(), QLocale::ShortFormat);
}
} // namespace

NotificationList::NotificationList(QWidget *parent) : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(8, 6, 8, 8);
    box->setSpacing(4);
    auto *header = new QHBoxLayout;
    title = new QLabel;
    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    title->setFont(bold);
    header->addWidget(title, 1);
    dndButton = new QToolButton;
    dndButton->setCheckable(true);
    dndButton->setAutoRaise(true);
    dndButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    dndButton->setIcon(QIcon::fromTheme("notifications-disabled-symbolic",
                                        QIcon::fromTheme("notifications-disabled")));
    dndButton->setText(luvarek::ltr("Do not disturb"));
    dndButton->setFocusPolicy(Qt::NoFocus);
    header->addWidget(dndButton);
    clearButton = new QToolButton;
    clearButton->setAutoRaise(true);
    clearButton->setIcon(
        QIcon::fromTheme("edit-clear-all-symbolic", QIcon::fromTheme("edit-clear")));
    if (clearButton->icon().isNull())
        clearButton->setText(luvarek::ltr("Clear"));
    clearButton->setToolTip(luvarek::ltr("Clear the list"));
    clearButton->setFocusPolicy(Qt::NoFocus);
    header->addWidget(clearButton);
    box->addLayout(header);
    state = new QLabel;
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    state->setFont(small);
    state->setWordWrap(true);
    box->addWidget(state);
    rows = new QVBoxLayout;
    rows->setSpacing(6);
    box->addLayout(rows);
    moreButton = new QToolButton;
    moreButton->setAutoRaise(true);
    moreButton->setFocusPolicy(Qt::NoFocus);
    box->addWidget(moreButton, 0, Qt::AlignRight);
    connect(dndButton, &QToolButton::clicked, this,
            [this](bool on)
            {
                QDBusInterface(Service, Path, Interface).call("SetDoNotDisturb", on);
                dnd = on;
                rebuild();
            });
    connect(clearButton, &QToolButton::clicked, this,
            [this]
            {
                QDBusInterface(Service, Path, Interface).call("Clear");
                entries = {};
                rebuild();
            });
    connect(moreButton, &QToolButton::clicked, this, &NotificationList::openSettings);
    QDBusConnection::sessionBus().connect(Service, Path, Interface, "Changed", this,
                                          SLOT(refresh()));
    rebuild();
}

void NotificationList::refresh()
{
    QDBusInterface history(Service, Path, Interface);
    QDBusReply<QString> list = history.call("History");
    available = list.isValid();
    if (!available)
    {
        entries = {};
        rebuild();
        return;
    }
    entries = QJsonDocument::fromJson(list.value().toUtf8()).array();
    QDBusReply<bool> quiet = history.call("DoNotDisturb");
    dnd = quiet.isValid() && quiet.value();
    QDBusReply<QString> untilReply = history.call("QuietUntil");
    until = untilReply.isValid() ? untilReply.value() : QString();
    rebuild();
}

void NotificationList::setEntries(const QJsonArray &list, bool doNotDisturb,
                                  const QString &quietUntil)
{
    available = true;
    entries = list;
    dnd = doNotDisturb;
    until = quietUntil;
    rebuild();
}

void NotificationList::setMaxShown(int n)
{
    n = std::clamp(n, 0, int(Shown));
    if (n == limit)
        return;
    limit = n;
    rebuild();
}

void NotificationList::rebuild()
{
    while (auto *item = rows->takeAt(0))
    {
        if (auto *w = item->widget())
        {
            w->hide(); // out of the layout now; don't draw it until it is deleted
            w->deleteLater();
        }
        delete item;
    }
    title->setText(entries.isEmpty()
                       ? luvarek::ltr("Notifications")
                       : luvarek::ltr("Notifications (%1)").arg(entries.size()));
    dndButton->setChecked(dnd);
    dndButton->setEnabled(available);
    clearButton->setEnabled(available && !entries.isEmpty());
    if (!available)
        state->setText(luvarek::ltr("The notification service is not running."));
    else if (dnd)
        state->setText(luvarek::ltr("Do not disturb: only critical notifications pop up; the rest stay here."));
    else if (!until.isEmpty())
        state->setText(
            luvarek::ltr("Do not disturb by schedule until %1.")
                .arg(until));
    else
        state->setText(entries.isEmpty() ? luvarek::ltr("No notifications.")
                                         : QString());
    state->setVisible(!state->text().isEmpty());
    const QFont base = font();
    QFont bold = base, small = base;
    bold.setWeight(QFont::DemiBold);
    small.setPointSizeF(base.pointSizeF() * 0.85);
    for (int i = 0; i < std::min<int>(limit, entries.size()); ++i)
    {
        const auto e = entries[i].toObject();
        auto *row = new QWidget;
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(8);
        auto *icon = new QLabel;
        const QIcon themed =
            QIcon::fromTheme(e.value("icon").toString(), QIcon::fromTheme("dialog-information"));
        icon->setPixmap(themed.pixmap(22, 22));
        icon->setFixedWidth(24);
        icon->setAlignment(Qt::AlignTop);
        h->addWidget(icon);
        auto *text = new QVBoxLayout;
        text->setSpacing(0);
        auto *top = new QHBoxLayout;
        auto *summary = new QLabel;
        summary->setFont(bold);
        const QString s = e.value("summary").toString().isEmpty() ? e.value("app").toString()
                                                                  : e.value("summary").toString();
        summary->setText(QFontMetrics(bold).elidedText(s, Qt::ElideRight, 240));
        summary->setToolTip(s);
        auto *when = new QLabel(ago(qint64(e.value("time").toDouble())));
        when->setFont(small);
        top->addWidget(summary, 1);
        top->addWidget(when);
        text->addLayout(top);
        const QString body = e.value("body").toString().simplified();
        if (!body.isEmpty())
        {
            auto *b = new QLabel(QFontMetrics(small).elidedText(body, Qt::ElideRight, 290));
            b->setFont(small);
            b->setTextFormat(Qt::PlainText);
            b->setToolTip(body);
            text->addWidget(b);
        }
        h->addLayout(text, 1);
        rows->addWidget(row);
    }
    moreButton->setText(entries.size() > limit
                            ? luvarek::ltr("See all (%1)…").arg(entries.size())
                            : luvarek::ltr("Notification settings…"));
}
} // namespace luvarek
