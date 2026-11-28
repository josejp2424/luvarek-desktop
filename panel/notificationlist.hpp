// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: the latest notifications and Do Not Disturb, inside the clock's popup (there is no
// bell in the tray). Data from Luvarek's notification service over D-Bus.
#pragma once
#include <QFrame>
#include <QJsonArray>

class QLabel;
class QToolButton;
class QVBoxLayout;

namespace luvarek
{
class NotificationList : public QFrame
{
    Q_OBJECT
  public:
    explicit NotificationList(QWidget *parent = nullptr);
    // For tests: show this list instead of asking the service.
    void setEntries(const QJsonArray &entries, bool doNotDisturb, const QString &quietUntil);
    static constexpr int Shown = 4;
    // The clock popup lowers this when the screen is too short (768 px laptops).
    void setMaxShown(int n);
    int maxShown() const
    {
        return limit;
    }
  public slots:
    void refresh();
  signals:
    void openSettings();

  private:
    void rebuild();
    QJsonArray entries;
    bool dnd = false;
    QString until;
    bool available = false;
    int limit = Shown;
    QLabel *title, *state;
    QToolButton *dndButton, *clearButton, *moreButton;
    QVBoxLayout *rows;
};
} // namespace luvarek
