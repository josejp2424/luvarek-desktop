// SPDX-License-Identifier: GPL-3.0-or-later
// dev26: notification bubbles in the style of xfce4-notifyd — selectable themes,
// corner, monitor, duration and opacity. Shared by the notification daemon and by
// Config's live preview, so the preview is the real widget.
#pragma once
#include <QTime>
#include <QColor>
#include <QIcon>
#include <QList>
#include <QPair>
#include <QStringList>
#include <QWidget>

class QLabel;
class QHBoxLayout;

namespace luvarek
{
struct NotifyTheme
{
    QString key;
    QColor background, text, dim, border, accent;
    int radius = 8, borderWidth = 1;
    bool stripe = false; // accent bar on the leading edge
};
// key, display name (English; translate it with luvarek::ltr, dev36)
struct NotifyThemeName
{
    const char *key, *en;
};
const QList<NotifyThemeName> &notifyThemes();
// "luvarek" follows the Qt palette (and so the Luvarek theme); the rest are fixed.
NotifyTheme notifyTheme(const QString &key, const QPalette &palette);

struct NotifySettings
{
    QString theme = "luvarek";
    QString position = "top-right"; // top-right, top-left, bottom-right, bottom-left
    QString showOn = "primary";     // primary, pointer
    int timeout = 3;                // seconds, for notifications that do not ask for one
    int opacity = 100;              // percent, needs a compositor
        bool doNotDisturb = false;
    // dev29: Do Not Disturb by the clock, e.g. 22:00 to 07:00 (crossing midnight is fine).
    bool scheduled = false;
    QTime quietFrom{22, 0}, quietTo{7, 0};
    bool inSchedule(const QTime &now) const;
    // Manual or scheduled: no popups except critical ones.
    bool quiet(const QTime &now) const
    {
        return doNotDisturb || inSchedule(now);
    }
    static QString path(); // ~/.config/luvarek/notifications.conf
    static NotifySettings read();
    bool write() const;
};

class NotifyPopup : public QWidget
{
    Q_OBJECT
  public:
    NotifyPopup(const NotifyTheme &theme, const QString &app, const QIcon &icon,
                const QString &summary, const QString &body,
                const QList<QPair<QString, QString>> &actions, QWidget *parent = nullptr,
                Qt::WindowFlags flags = {});
    static Qt::WindowFlags windowFlags();

  signals:
    void dismissed(); // close button
    void activated(); // click on the bubble
    void actionInvoked(const QString &key);
    void hovered(bool inside);

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

  private:
    NotifyTheme theme;
};
} // namespace luvarek
