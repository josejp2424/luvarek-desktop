// SPDX-License-Identifier: GPL-3.0-or-later
// Widgets of the system monitor, drawn like the GTK3 Essora Monitor: cards, circular
// gauges, history graphs, CPU/temperature dials and per-core bars. They follow the
// Qt palette (the Luvarek theme) the way the GTK version follows the GTK theme.
#pragma once
#include <QFrame>
#include <QList>
#include <QStyledItemDelegate>
#include <QVector>
#include <QWidget>

class QGridLayout;
class QLabel;
class QTabBar;
class QStackedWidget;
class QHBoxLayout;

namespace luvarek::monitor
{
constexpr int HistoryLength = 150;

bool isDark(const QPalette &palette);
QColor statusColor(const QWidget *w, int level); // 0 ok, 1 warning, 2 critical
QColor alpha(QColor c, double a);
QColor mix(const QColor &a, const QColor &b, double t); // a*(1-t) + b*t
QString hex(const QColor &c);

// A titled section with the theme's base colour, a thin border and rounded corners.
class Card : public QFrame
{
public:
    explicit Card(const QString &title, QWidget *child = nullptr, QWidget *parent = nullptr);
    void setChild(QWidget *child);
    void setChildLayout(QLayout *layout);

protected:
    void paintEvent(QPaintEvent *) override;
    void changeEvent(QEvent *) override;

private:
    QLabel *title_ = nullptr;
    void restyle();
};

// 270° arc gauge with a title, a big label and a small line below.
class Gauge : public QWidget
{
public:
    Gauge(const QString &title, bool highIsBad, QWidget *parent = nullptr);
    void set(double fraction, const QString &label, const QString &sub); // fraction < 0: no data
    void setLevel(int level); // -1: automatic from the thresholds
    QSize sizeHint() const override { return {170, 150}; }
    QSize minimumSizeHint() const override { return {150, 140}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString title_, label_, sub_;
    double fraction_ = -1;
    bool highIsBad_;
    int level_ = -1;
};

// Line graph of the last HistoryLength samples, up to three series.
class Graph : public QWidget
{
public:
    enum Colour { Accent, Warning, Success };
    Graph(const QString &title, const QString &unit, const QStringList &names, const QList<Colour> &colours,
          double fixedMax, QWidget *parent = nullptr);
    void push(const QVector<double> &values);
    void clear();
    QSize sizeHint() const override { return {200, 130}; }
    QSize minimumSizeHint() const override { return {200, 130}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString title_, unit_;
    QStringList names_;
    QList<Colour> colours_;
    double fixedMax_;
    QList<QVector<double>> series_;
};

// The CPU load dial and the CPU temperature dial of the Processes tab.
class Dial : public QWidget
{
public:
    enum Mode { CpuLoad, Temperature };
    explicit Dial(Mode mode, QWidget *parent = nullptr);
    void setLoad(double percent);
    void setTemperature(bool valid, double celsius, double high, double critical);
    QSize sizeHint() const override { return {176, 160}; }
    QSize minimumSizeHint() const override { return {176, 160}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Mode mode_;
    double value_ = 0;
    bool valid_ = false;
    double high_ = 0, critical_ = 0;
};

// Usage and frequency bars, one per logical CPU, in one or two columns.
class CoresView : public QWidget
{
public:
    explicit CoresView(QWidget *parent = nullptr);
    void setData(const QVector<double> &percent, const QVector<unsigned> &mhz);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVector<double> percent_;
    QVector<unsigned> mhz_;
};

// "Free space" column of the partitions table: a progress bar with the text on it.
class ProgressDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

// Key/value grid in `columns` pairs; values are selectable labels, "—" until set.
QGridLayout *infoGrid(const QStringList &keys, QList<QLabel *> &values, int columns);

// Header strip of the window: tabs on the left, an action widget on the right, painted
// like the GTK notebook header (selected tab underlined with the accent colour).
class TabHeader : public QFrame
{
public:
    explicit TabHeader(QWidget *parent = nullptr);
    QTabBar *tabs() const { return tabs_; }
    void setActionWidget(QWidget *w);

protected:
    void paintEvent(QPaintEvent *) override;
    void changeEvent(QEvent *) override;

private:
    QTabBar *tabs_;
    QHBoxLayout *layout_;
    void restyle();
};
} // namespace luvarek::monitor
