// SPDX-License-Identifier: GPL-3.0-or-later
#include "extrapages.hpp"
#include "../core/i18n.hpp"
#include "notifypopup.hpp"
#include "sessionsettings.hpp"
#include "switch.hpp"
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDateTime>
#include <QFileDialog>
#include <QTimeEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace luvarek
{
namespace
{
void section(QVBoxLayout *box, const QString &title)
{
    auto *label = new QLabel(title);
    label->setObjectName("section");
    box->addWidget(label);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setObjectName("line");
    box->addWidget(line);
}
void note(QVBoxLayout *box, const QString &text)
{
    auto *l = new QLabel(text);
    l->setWordWrap(true);
    l->setObjectName("note");
    box->addWidget(l);
}
QFormLayout *form(QVBoxLayout *box)
{
    auto *f = new QFormLayout;
    f->setHorizontalSpacing(14);
    f->setVerticalSpacing(10);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    box->addLayout(f);
    return f;
}
void select(QComboBox *box, const QString &value)
{
    const int i = box->findData(value);
    box->setCurrentIndex(i < 0 ? 0 : i);
}
const char *kNotifyService = "org.freedesktop.Notifications";
} // namespace

// ---------------------------------------------------------------- notifications

NotificationsPage::NotificationsPage(QWidget *parent) : ExtraPage(parent)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    note(box, luvarek::ltr("Notification bubbles, like xfce4-notifyd: theme, corner, monitor and how long "
                "they stay. "
                "Changes apply to the next notification after Apply."));
    section(box, luvarek::ltr("Appearance"));
    auto *f = form(box);
    theme = new QComboBox;
    for (const auto &n : notifyThemes())
        theme->addItem(luvarek::ltr(n.en), QString::fromLatin1(n.key));
    f->addRow(luvarek::ltr("Theme"), theme);
    opacity = new QSpinBox;
    opacity->setRange(30, 100);
    opacity->setSuffix(" %");
    opacity->setToolTip(luvarek::ltr("Needs a compositor (Picom)."));
    f->addRow(luvarek::ltr("Opacity"), opacity);
    previewHost = new QWidget;
    auto *ph = new QHBoxLayout(previewHost);
    ph->setContentsMargins(0, 6, 0, 6);
    box->addWidget(previewHost);

    section(box, luvarek::ltr("Behaviour"));
    f = form(box);
    position = new QComboBox;
    position->addItem(luvarek::ltr("Top right"), "top-right");
    position->addItem(luvarek::ltr("Top left"), "top-left");
    position->addItem(luvarek::ltr("Bottom right"), "bottom-right");
    position->addItem(luvarek::ltr("Bottom left"), "bottom-left");
    f->addRow(luvarek::ltr("Position"), position);
    showOn = new QComboBox;
    showOn->addItem(luvarek::ltr("Primary monitor"), "primary");
    showOn->addItem(luvarek::ltr("Monitor with the mouse pointer"),
                    "pointer");
    f->addRow(luvarek::ltr("Show on"), showOn);
    timeout = new QSpinBox;
    timeout->setRange(1, 120);
    timeout->setSuffix(luvarek::ltr(" seconds"));
    f->addRow(luvarek::ltr("Hide after"), timeout);
    dnd = new Switch(luvarek::ltr("Do not disturb (only critical notifications are shown)"));
        box->addWidget(dnd);
    // dev29: by the clock as well.
    auto *quietRow = new QHBoxLayout;
    scheduled = new Switch(luvarek::ltr("Also every day from"));
    quietFrom = new QTimeEdit;
    quietTo = new QTimeEdit;
    for (auto *e : {quietFrom, quietTo})
        e->setDisplayFormat("HH:mm");
    quietRow->addWidget(scheduled);
    quietRow->addWidget(quietFrom);
    quietRow->addWidget(new QLabel(luvarek::ltr("to")));
    quietRow->addWidget(quietTo);
    quietRow->addStretch();
    box->addLayout(quietRow);
    note(box, luvarek::ltr("Programs that ask for their own duration keep it; critical ones stay until you "
                "close them. "
                "The pointer over a bubble pauses it; a right click closes it."));
    auto *test = new QPushButton(
        luvarek::ltr("Apply and send a test notification"));
    box->addWidget(test, 0, Qt::AlignLeft);

    section(box, luvarek::ltr("Recent notifications"));
    log = new QListWidget;
    log->setMinimumHeight(140);
    log->setSelectionMode(QAbstractItemView::NoSelection);
    box->addWidget(log);
    auto *logRow = new QHBoxLayout;
    logNote = new QLabel;
    logNote->setObjectName("note");
    logNote->setWordWrap(true);
    logRow->addWidget(logNote, 1);
    auto *clear = new QPushButton(luvarek::ltr("Clear"));
    logRow->addWidget(clear);
    box->addLayout(logRow);
    box->addStretch();

    connect(theme, &QComboBox::currentIndexChanged, this, &NotificationsPage::updatePreview);
    connect(test, &QPushButton::clicked, this, &NotificationsPage::sendTest);
    connect(clear, &QPushButton::clicked, this,
            [this]
            {
                QDBusInterface(kNotifyService, "/org/luvarek/NotificationHistory",
                               "org.luvarek.NotificationHistory")
                    .call("Clear");
                refreshLog();
            });
    load();
}

void NotificationsPage::load()
{
    const auto n = NotifySettings::read();
    select(theme, n.theme);
    select(position, n.position);
    select(showOn, n.showOn);
    timeout->setValue(n.timeout);
    opacity->setValue(n.opacity);
        dnd->setChecked(n.doNotDisturb);
    scheduled->setChecked(n.scheduled);
    quietFrom->setTime(n.quietFrom);
    quietTo->setTime(n.quietTo);
    updatePreview();
    refreshLog();
}

bool NotificationsPage::save(QString *error)
{
    NotifySettings n;
    n.theme = theme->currentData().toString();
    n.position = position->currentData().toString();
    n.showOn = showOn->currentData().toString();
    n.timeout = timeout->value();
    n.opacity = opacity->value();
        n.doNotDisturb = dnd->isChecked();
    n.scheduled = scheduled->isChecked();
    n.quietFrom = quietFrom->time();
    n.quietTo = quietTo->time();
    if (!n.write())
    {
        if (error)
            *error = luvarek::ltr("Could not save the notification settings");
        return false;
    }
    return true;
}

void NotificationsPage::updatePreview()
{
    // The real bubble widget, embedded, with the chosen theme.
    auto *layout = static_cast<QHBoxLayout *>(previewHost->layout());
    while (auto *item = layout->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    const auto chosen = notifyTheme(theme->currentData().toString(), palette());
    auto *sample = new NotifyPopup(chosen, QStringLiteral("Essora Update"),
                                   QIcon::fromTheme("system-software-update"),
                                   luvarek::ltr("3 updates available"),
                                   luvarek::ltr("Open the package manager to install them."),
                                   {{"install", luvarek::ltr("Install")}}, previewHost);
    layout->addWidget(sample);
    layout->addStretch();
}

void NotificationsPage::sendTest()
{
    QString error;
    if (!save(&error))
    {
        logNote->setText(error);
        return;
    }
    QDBusInterface n(kNotifyService, "/org/freedesktop/Notifications", kNotifyService);
    QDBusReply<uint> id =
        n.call("Notify", QStringLiteral("Luvarek"), uint(0),
               QStringLiteral("preferences-desktop-notification"),
               luvarek::ltr("Test notification"),
               luvarek::ltr("This is how notifications look now."),
               QStringList(), QVariantMap(), -1);
    if (!id.isValid())
        logNote->setText(luvarek::ltr("No notification daemon is running."));
    QTimer::singleShot(300, this, &NotificationsPage::refreshLog);
}

void NotificationsPage::refreshLog()
{
    log->clear();
    QDBusInterface history(kNotifyService, "/org/luvarek/NotificationHistory",
                           "org.luvarek.NotificationHistory");
    QDBusReply<QString> reply = history.call("History");
    if (!reply.isValid())
    {
        logNote->setText(
            luvarek::ltr("The history is kept by Luvarek's notification service, which is not running "
              "(another one, such as dunst, may be)."));
        return;
    }
    const auto entries = QJsonDocument::fromJson(reply.value().toUtf8()).array();
    const QLocale locale = QLocale::system();
    for (const auto &v : entries)
    {
        const auto o = v.toObject();
        const auto when = QDateTime::fromSecsSinceEpoch(o.value("time").toInteger());
        auto *item = new QListWidgetItem(
            QIcon::fromTheme(o.value("icon").toString(), QIcon::fromTheme("dialog-information")),
            QStringLiteral("%1 · %2 — %3%4")
                .arg(locale.toString(when, "d MMM HH:mm"), o.value("app").toString(),
                     o.value("summary").toString(),
                     o.value("body").toString().isEmpty()
                         ? QString()
                         : ": " + o.value("body").toString().simplified()));
        log->addItem(item);
    }
    logNote->setText(entries.isEmpty() ? luvarek::ltr("No notifications since login.")
                                       : luvarek::ltr("Last 50, kept only until logout."));
}

// ---------------------------------------------------------------- session

SessionPage::SessionPage(QWidget *parent) : ExtraPage(parent)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    section(box, luvarek::ltr("Screen lock"));
    lock = new Switch(
        luvarek::ltr("Lock the screen when the computer is idle"));
    box->addWidget(lock);
    auto *f = form(box);
    lockMinutes = new QSpinBox;
    lockMinutes->setRange(1, 240);
    lockMinutes->setSuffix(luvarek::ltr(" minutes"));
    f->addRow(luvarek::ltr("After"), lockMinutes);
    lockOnSuspend = new Switch(luvarek::ltr("Lock before suspending"));
    box->addWidget(lockOnSuspend);
    f = form(box);
    locker = new QLineEdit;
    locker->setPlaceholderText(
        luvarek::ltr("Automatic: xsecurelock, i3lock or slock"));
    f->addRow(luvarek::ltr("Lock program"), locker);
    lockerNote = new QLabel;
    lockerNote->setObjectName("note");
    lockerNote->setWordWrap(true);
    box->addWidget(lockerNote);
    note(box, luvarek::ltr("Super+L locks now. Luvarek uses a proven locker instead of drawing its own, and "
                "xss-lock to "
                "lock on idle and before suspend (with elogind). A custom program must not fork "
                "(i3lock --nofork)."));

    section(box, luvarek::ltr("Power"));
    f = form(box);
    suspendAC = new QSpinBox;
    suspendAC->setRange(0, 600);
    suspendAC->setSuffix(luvarek::ltr(" minutes"));
    suspendAC->setSpecialValueText(luvarek::ltr("Never"));
    f->addRow(luvarek::ltr("Suspend when idle, plugged in"), suspendAC);
    suspendBattery = new QSpinBox;
    suspendBattery->setRange(0, 600);
    suspendBattery->setSuffix(luvarek::ltr(" minutes"));
    suspendBattery->setSpecialValueText(luvarek::ltr("Never"));
    f->addRow(luvarek::ltr("Suspend when idle, on battery"), suspendBattery);
    note(box, luvarek::ltr("Suspend goes through elogind (login1). Video players and browsers that ask the "
                "desktop to keep "
                "the screen on (org.freedesktop.ScreenSaver) prevent both locking and suspending "
                "while they play."));

    section(box, luvarek::ltr("Keyboard"));
    f = form(box);
    layouts = new QLineEdit;
    layouts->setPlaceholderText(luvarek::ltr("e.g. es,us — empty: keep the system's layout"));
    f->addRow(luvarek::ltr("Layouts"), layouts);
    layoutSwitch = new QComboBox;
    layoutSwitch->addItem("Alt+Shift", "grp:alt_shift_toggle");
    layoutSwitch->addItem("Ctrl+Shift", "grp:ctrl_shift_toggle");
    layoutSwitch->addItem("Super+Space", "grp:win_space_toggle");
    layoutSwitch->addItem(luvarek::ltr("Caps Lock"), "grp:caps_toggle");
    layoutSwitch->addItem(luvarek::ltr("None (panel only)"), "");
    f->addRow(luvarek::ltr("Switch with"), layoutSwitch);
    note(box, luvarek::ltr("With two or more layouts the panel shows the current one (ES, US…); click it for "
                "the next one."));

    section(box, luvarek::ltr("Screenshots"));
    f = form(box);
    screenshots = new QLineEdit;
    auto *choose = new QPushButton(luvarek::ltr("Choose…"));
    auto *row = new QWidget;
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(screenshots, 1);
    h->addWidget(choose);
    f->addRow(luvarek::ltr("Folder"), row);
    connect(choose, &QPushButton::clicked, this,
            [this]
            {
                const auto dir = QFileDialog::getExistingDirectory(
                    this, luvarek::ltr("Screenshot folder"), screenshots->text());
                if (!dir.isEmpty())
                    screenshots->setText(dir);
            });
    note(box, luvarek::ltr("Print — whole screen · Alt+Print — active window · Shift+Print — choose an area. "
                "The image is also copied to the clipboard."));
    box->addStretch();
    connect(lock, &QCheckBox::toggled, lockMinutes, &QWidget::setEnabled);
    load();
}

void SessionPage::load()
{
    const auto s = SessionSettings::read();
    lock->setChecked(s.lock);
    lockMinutes->setValue(s.lockMinutes);
    lockMinutes->setEnabled(s.lock);
    lockOnSuspend->setChecked(s.lockOnSuspend);
    locker->setText(s.locker == "auto" ? QString() : s.locker);
    suspendAC->setValue(s.suspendOnAC);
    suspendBattery->setValue(s.suspendOnBattery);
    layouts->setText(s.layouts.join(','));
    select(layoutSwitch, s.layoutSwitch);
    screenshots->setText(s.screenshotDir.isEmpty() ? s.screenshotDirectory() : s.screenshotDir);
    QStringList found;
    for (const char *name : {"xss-lock", "xsecurelock", "i3lock", "slock"})
        if (!QStandardPaths::findExecutable(name).isEmpty())
            found << name;
    const bool haveLocker =
        found.contains("xsecurelock") || found.contains("i3lock") || found.contains("slock");
    lockerNote->setText(
        !haveLocker ? luvarek::ltr("No screen locker is installed: install i3lock or xsecurelock.")
        : !found.contains("xss-lock")
            ? luvarek::ltr("xss-lock is not installed: the screen locks on idle, but not before suspend.")
            : luvarek::ltr("Installed: ") + found.join(", "));
}

bool SessionPage::save(QString *error)
{
    SessionSettings s = SessionSettings::read();
    s.lock = lock->isChecked();
    s.lockMinutes = lockMinutes->value();
    s.lockOnSuspend = lockOnSuspend->isChecked();
    s.locker =
        locker->text().trimmed().isEmpty() ? QStringLiteral("auto") : locker->text().trimmed();
    s.suspendOnAC = suspendAC->value();
    s.suspendOnBattery = suspendBattery->value();
    s.layouts.clear();
    for (auto l : layouts->text().split(',', Qt::SkipEmptyParts))
        if (!(l = l.trimmed().toLower()).isEmpty())
            s.layouts << l;
    s.layoutSwitch = layoutSwitch->currentData().toString();
    const QString dir = screenshots->text().trimmed();
    SessionSettings defaults;
    s.screenshotDir = dir == defaults.screenshotDirectory() ? QString() : dir;
    if (!s.write())
    {
        if (error)
            *error = luvarek::ltr("Could not save the lock, power and keyboard settings");
        return false;
    }
    return true;
}
} // namespace luvarek
