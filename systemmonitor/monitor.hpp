// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek System Monitor (0.1.4-17): the GTK3 Essora Monitor layout in Qt6 —
// Disk, Memory and Processes (with the CPU temperature) — plus Network.
#pragma once
#include "monitormodel.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace luvarek::monitor
{
class Card;
class CoresView;
class Dial;
class Elevated;
class Gauge;
class Graph;

QSettings &uiSettings();

// GTK-like expander: a disclosure triangle and a label that show or hide `content`.
class Expander : public QWidget
{
public:
    Expander(const QString &title, const QString &key, QWidget *content, QWidget *parent = nullptr);
    bool expanded() const;
    std::function<void(bool)> toggled;

private:
    QToolButton *button_;
    QWidget *content_;
};

// A small spinning arc, as GtkSpinner.
class Spinner : public QWidget
{
public:
    explicit Spinner(QWidget *parent = nullptr);
    void start();
    void stop();
    QSize sizeHint() const override { return {16, 16}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QTimer timer_;
    int angle_ = 0;
};

class DiskTab : public QScrollArea
{
public:
    explicit DiskTab(QWidget *parent = nullptr);
    void setActive(bool active);
    // Reads SMART of every disk as root (asks for authorization unless already root).
    void readSmart();

private:
    QList<DiskInfo> disks_;
    QString selected_;
    Elevated *elevated_;
    QComboBox *combo_;
    QPushButton *button_;
    Spinner *spinner_;
    QLabel *status_, *verdict_, *problems_;
    Gauge *health_, *life_, *temperature_, *free_;
    Graph *io_;
    QList<QLabel *> info_;
    QTreeWidget *parts_, *attrs_;
    QTimer timer_;
    unsigned ticks_ = 0;
    bool prevValid_ = false;
    quint64 prevRead_ = 0, prevWrite_ = 0;
    QElapsedTimer prevTime_;
    bool attempted_ = false;
    qint64 smartTime_ = 0;

    DiskInfo *current();
    void rescan(bool force);
    void rebuildCombo();
    void updateView();
    void updatePartitions(const DiskInfo *d);
    void updateStatusLine();
    void tick();
};

class MemoryTab : public QScrollArea
{
public:
    explicit MemoryTab(QWidget *parent = nullptr);
    void setActive(bool active);

private:
    Gauge *ram_, *swap_, *wear_;
    Graph *usage_, *swapIo_;
    QList<QLabel *> info_;
    QTreeWidget *swaps_;
    QTimer timer_;
    bool prevValid_ = false;
    quint64 prevIn_ = 0, prevOut_ = 0;
    QElapsedTimer prevTime_;
    void tick();
};

class ProcessTab : public QWidget
{
public:
    explicit ProcessTab(QWidget *parent = nullptr);
    void setActive(bool active);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct Tick
    {
        quint64 total = 0, busy = 0;
    };
    Dial *cpuDial_, *tempDial_;
    CoresView *cores_;
    QLabel *headline_, *freq_, *minmax_, *limits_, *model_, *topology_;
    QLabel *summary_, *top_, *system_, *status_;
    Graph *cpuHistory_, *tempHistory_;
    Expander *sensorsExpander_;
    QWidget *sensorRows_;
    QVBoxLayout *sensorLayout_;
    QLineEdit *search_;
    QTreeWidget *list_;
    Elevated *elevated_;
    QTimer timer_;
    QVector<Tick> cur_;
    bool primed_ = false;
    double total_ = 0;
    QVector<double> corePct_;
    quint64 sysDelta_ = 0, memTotal_ = 0;
    QHash<uint, quint64> ticks_;
    bool tempExtrema_ = false;
    double tempMin_ = 0, tempMax_ = 0;
    QString tempSource_;
    void readCpu();
    void refresh();
    void refreshSensors();
    void cpuIdentity();
    void applyFilter();
    void signal(int sig);
};

class NetworkTab : public QScrollArea
{
public:
    explicit NetworkTab(QWidget *parent = nullptr);
    void setActive(bool active);

private:
    Graph *graph_;
    QTreeWidget *table_;
    QTimer timer_;
    QHash<QString, QPair<quint64, quint64>> previous_;
    QElapsedTimer elapsed_;
    void tick();
};
} // namespace luvarek::monitor
