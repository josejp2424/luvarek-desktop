// SPDX-License-Identifier: GPL-3.0-or-later
// dev26 pages of Luvarek Config: Notifications, and Lock, power & keyboard.
#pragma once
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QLabel;
class QTimeEdit;

namespace luvarek
{
class ExtraPage : public QWidget
{
  public:
    using QWidget::QWidget;
    virtual void load() = 0;
    virtual bool save(QString *error) = 0;
};

class NotificationsPage : public ExtraPage
{
  public:
    explicit NotificationsPage(QWidget *parent = nullptr);
    void load() override;
    bool save(QString *error) override;

  private:
    void updatePreview();
    void sendTest();
    void refreshLog();
    QComboBox *theme, *position, *showOn;
    QSpinBox *timeout, *opacity;
        QCheckBox *dnd, *scheduled;
    QTimeEdit *quietFrom, *quietTo;
    QWidget *previewHost;
    QListWidget *log;
    QLabel *logNote;
};

class SessionPage : public ExtraPage
{
  public:
    explicit SessionPage(QWidget *parent = nullptr);
    void load() override;
    bool save(QString *error) override;

  private:
    QCheckBox *lock, *lockOnSuspend;
    QSpinBox *lockMinutes, *suspendAC, *suspendBattery;
    QLineEdit *locker, *layouts, *screenshots;
    QComboBox *layoutSwitch;
    QLabel *lockerNote;
};
} // namespace luvarek
