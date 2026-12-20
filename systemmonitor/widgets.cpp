// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from the Cairo drawing of the GTK3 Essora Monitor (util.c, proc_tab.c,
// sensor_tab.c): same geometry, line widths, alphas and font sizes.
#include "widgets.hpp"
#include "monitormodel.hpp"

#include <QApplication>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionProgressBar>
#include <QTabBar>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace luvarek::monitor
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

QFont pixelFont(const QWidget *w, double px, bool bold)
{
    QFont f = w->font();
    f.setPixelSize(int(std::lround(px)));
    f.setBold(bold);
    return f;
}

// Text on a baseline; align 0 = left, 0.5 = centre, 1 = right (like text_draw()).
void drawText(QPainter &p, const QString &s, double x, double y, double align)
{
    double w = QFontMetricsF(p.font()).horizontalAdvance(s);
    p.drawText(QPointF(x - w * align, y), s);
}

// Foreground of drawings that sit on a card (base colour) or on the window.
QColor ink(const QWidget *w) { return w->palette().color(QPalette::Text); }

// A label at 70 % opacity that follows palette changes (info grid keys).
class DimLabel : public QLabel
{
public:
    explicit DimLabel(const QString &text) : QLabel(text) { restyle(); }

protected:
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::PaletteChange && !busy_)
            restyle();
        QLabel::changeEvent(e);
    }

private:
    bool busy_ = false;
    void restyle()
    {
        busy_ = true;
        QPalette p = palette();
        QColor c = QApplication::palette().color(QPalette::Text);
        c.setAlphaF(0.7);
        p.setColor(QPalette::WindowText, c);
        setPalette(p);
        busy_ = false;
    }
};
} // namespace

bool isDark(const QPalette &p) { return p.color(QPalette::Window).lightness() < 128; }

QColor statusColor(const QWidget *w, int level) { return levelColor(level, isDark(w->palette())); }

QColor alpha(QColor c, double a)
{
    c.setAlphaF(std::clamp(a, 0.0, 1.0));
    return c;
}

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
                            float(a.blueF() * (1 - t) + b.blueF() * t));
}

QString hex(const QColor &c) { return c.name(QColor::HexRgb); }

// ------------------------------------------------------------------ Card
Card::Card(const QString &title, QWidget *child, QWidget *parent) : QFrame(parent)
{
    auto v = new QVBoxLayout(this);
    v->setContentsMargins(13, 13, 13, 13); // 1 px border + 12 px padding
    v->setSpacing(8);
    if (!title.isEmpty())
    {
        title_ = new QLabel(title);
        QFont f = title_->font();
        f.setBold(true);
        title_->setFont(f);
        v->addWidget(title_);
    }
    if (child)
        v->addWidget(child, 1);
    restyle();
}

void Card::setChild(QWidget *child) { static_cast<QVBoxLayout *>(layout())->addWidget(child, 1); }

void Card::setChildLayout(QLayout *l) { static_cast<QVBoxLayout *>(layout())->addLayout(l, 1); }

void Card::restyle()
{
    if (!title_)
        return;
    QPalette p = title_->palette();
    p.setColor(QPalette::WindowText, alpha(palette().color(QPalette::Text), 0.75));
    title_->setPalette(p);
}

void Card::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange)
        restyle();
    QFrame::changeEvent(e);
}

void Card::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(alpha(palette().color(QPalette::Text), 0.15), 1));
    p.setBrush(palette().color(QPalette::Base));
    p.drawRoundedRect(r, 8, 8);
}

// ------------------------------------------------------------------ Gauge
Gauge::Gauge(const QString &title, bool highIsBad, QWidget *parent)
    : QWidget(parent), title_(title), highIsBad_(highIsBad)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void Gauge::set(double fraction, const QString &label, const QString &sub)
{
    fraction_ = fraction;
    label_ = label;
    sub_ = sub;
    update();
}

void Gauge::setLevel(int level)
{
    level_ = level;
    update();
}

void Gauge::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double W = width(), H = height();
    const QColor fg = ink(this);
    int level = 0;
    if (level_ >= 0)
        level = level_;
    else if (fraction_ >= 0)
        level = highIsBad_ ? (fraction_ > 0.85 ? 2 : fraction_ > 0.65 ? 1 : 0)
                           : (fraction_ < 0.20 ? 2 : fraction_ < 0.50 ? 1 : 0);

    const double top = 22, cx = W / 2.0;
    double r = std::max(20.0, std::min(W / 2.0 - 14, (H - top) / 2.0 - 8));
    const double cy = top + (H - top) / 2.0;

    p.setPen(fg);
    p.setFont(pixelFont(this, 11, true));
    drawText(p, title_, cx, 14, 0.5);

    QRectF box(cx - r, cy - r, 2 * r, 2 * r);
    QPen pen(alpha(fg, 0.15), 12, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    p.drawArc(box, 225 * 16, -270 * 16);
    if (fraction_ >= 0)
    {
        double f = std::clamp(fraction_, 0.0, 1.0);
        if (f > 0.005)
        {
            pen.setColor(statusColor(this, level));
            p.setPen(pen);
            p.drawArc(box, 225 * 16, -int(std::lround(270 * 16 * f)));
        }
    }
    p.setPen(fg);
    p.setFont(pixelFont(this, 20, true));
    drawText(p, label_, cx, cy + 6, 0.5);
    p.setPen(alpha(fg, 0.75));
    p.setFont(pixelFont(this, 10, false));
    // Below the opening of the arc, so it never overlaps it.
    drawText(p, sub_, cx, std::min(cy + r * 0.707 + 16, H - 4.0), 0.5);
}

// ------------------------------------------------------------------ Graph
Graph::Graph(const QString &title, const QString &unit, const QStringList &names, const QList<Colour> &colours,
             double fixedMax, QWidget *parent)
    : QWidget(parent), title_(title), unit_(unit), names_(names), colours_(colours), fixedMax_(fixedMax)
{
    for (int i = 0; i < colours_.size(); ++i)
        series_.append(QVector<double>());
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void Graph::push(const QVector<double> &values)
{
    for (int s = 0; s < series_.size(); ++s)
    {
        series_[s].append(s < values.size() ? values[s] : 0.0);
        if (series_[s].size() > HistoryLength)
            series_[s].removeFirst();
    }
    update();
}

void Graph::clear()
{
    for (auto &s : series_)
        s.clear();
    update();
}

void Graph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double W = width(), H = height();
    const QColor fg = ink(this);
    QList<QColor> col;
    for (auto c : colours_)
        col << (c == Accent ? palette().color(QPalette::Highlight) : statusColor(this, c == Warning ? 1 : 0));

    const double ml = 58, mr = 10, mt = 24, mb = 8;
    const double pw = W - ml - mr, ph = H - mt - mb;
    if (pw < 10 || ph < 10)
        return;
    int n = series_.isEmpty() ? 0 : int(series_[0].size());
    double max = fixedMax_;
    if (max <= 0)
    {
        max = 0;
        for (const auto &s : series_)
            for (double v : s)
                max = std::max(max, v);
        max = std::max(max, 1.0) * 1.2;
    }
    QString unit = unit_;
    double div = 1;
    if (unit == QLatin1String("KB/s") && max >= 2048)
    {
        div = 1024;
        unit = QStringLiteral("MB/s");
    }

    p.setFont(pixelFont(this, 10, false));
    for (int k = 0; k <= 4; ++k)
    {
        double y = mt + ph * k / 4.0 + 0.5;
        p.setPen(QPen(alpha(fg, 0.15), 1));
        p.drawLine(QPointF(ml, y), QPointF(ml + pw, y));
        double val = max / div * (1.0 - k / 4.0);
        p.setPen(alpha(fg, 0.7));
        drawText(p, QLocale().toString(val, 'f', val >= 10 ? 0 : 1) + ' ' + unit, 4, y + 3.5, 0);
    }
    if (n > 1)
        for (int s = 0; s < series_.size(); ++s)
        {
            QPainterPath line;
            double firstX = 0, lastX = 0;
            for (int i = 0; i < n; ++i)
            {
                double x = ml + pw * double(HistoryLength - n + i) / (HistoryLength - 1);
                double v = std::clamp(series_[s][i], 0.0, max);
                double y = mt + ph * (1.0 - v / max);
                if (!i)
                {
                    line.moveTo(x, y);
                    firstX = x;
                }
                else
                    line.lineTo(x, y);
                lastX = x;
            }
            QPainterPath area = line;
            area.lineTo(lastX, mt + ph);
            area.lineTo(firstX, mt + ph);
            area.closeSubpath();
            p.fillPath(area, alpha(col[s], 0.15));
            p.setPen(QPen(col[s], 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawPath(line);
        }

    p.setPen(fg);
    p.setFont(pixelFont(this, 11, true));
    drawText(p, title_, 4, 14, 0);

    p.setFont(pixelFont(this, 10, false));
    double x = W - mr;
    for (int s = int(series_.size()) - 1; s >= 0; --s)
    {
        if (s >= names_.size() || names_[s].isEmpty())
            continue;
        x -= QFontMetricsF(p.font()).horizontalAdvance(names_[s]);
        p.setPen(alpha(fg, 0.85));
        drawText(p, names_[s], x, 14, 0);
        x -= 12;
        p.fillRect(QRectF(x, 6, 8, 8), col[s]);
        x -= 12;
    }
}

// ------------------------------------------------------------------ Dial
Dial::Dial(Mode mode, QWidget *parent) : QWidget(parent), mode_(mode)
{
    setFixedSize(176, 160);
}

void Dial::setLoad(double percent)
{
    value_ = std::clamp(percent, 0.0, 100.0);
    valid_ = true;
    update();
}

void Dial::setTemperature(bool valid, double celsius, double high, double critical)
{
    valid_ = valid;
    value_ = celsius;
    high_ = high;
    critical_ = critical;
    update();
}

void Dial::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double W = width(), H = height(), cx = W / 2.0, cy = H / 2.0;
    const double radius = std::min(W, H) * 0.32;
    const double start = 2.35, sweep = 4.72; // radians, clockwise as in Cairo
    const QColor fg = ink(this);
    QColor accent = palette().color(QPalette::Highlight);
    if (mode_ == Temperature && valid_)
    {
        if (critical_ > 0 && value_ >= critical_)
            accent = statusColor(this, 2);
        else if (high_ > 0 && value_ >= high_)
            accent = statusColor(this, 1);
    }
    for (int i = 0; i <= 48; ++i)
    {
        double a = start + sweep * i / 48.0;
        bool major = i % 8 == 0;
        p.setPen(QPen(alpha(fg, major ? 0.5 : 0.24), major ? 1.3 : 0.7));
        double r0 = radius + (major ? 10 : 13), r1 = radius + 17;
        p.drawLine(QPointF(cx + std::cos(a) * r0, cy + std::sin(a) * r0),
                   QPointF(cx + std::cos(a) * r1, cy + std::sin(a) * r1));
    }
    const QRectF box(cx - radius, cy - radius, 2 * radius, 2 * radius);
    const double deg = 180.0 / Pi;
    const int qtStart = int(std::lround(-start * deg * 16));
    p.setPen(QPen(alpha(fg, 0.13), 9, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(box, qtStart, int(std::lround(-sweep * deg * 16)));

    double ratio = 0;
    if (mode_ == CpuLoad)
        ratio = value_ / 100.0;
    else if (valid_)
    {
        double scale = critical_ > 0 ? critical_ : high_ > 0 ? high_ : 100.0;
        ratio = std::clamp(value_ / scale, 0.0, 1.0);
    }
    if (valid_ && ratio > 0)
    {
        p.setPen(QPen(accent, 9, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(box, qtStart, int(std::lround(-sweep * ratio * deg * 16)));
    }

    if (mode_ == CpuLoad)
    {
        p.setPen(fg);
        p.setFont(pixelFont(this, 29, true));
        drawText(p, QLocale().toString(value_, 'f', 0) + '%', cx, cy + 3, 0.5);
        p.setFont(pixelFont(this, 11, false));
        drawText(p, QStringLiteral("CPU"), cx, cy + 23, 0.5);
        return;
    }
    p.setPen(QPen(alpha(fg, 0.14), 1));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(cx, cy), radius * 0.72, radius * 0.72);

    QString text = valid_ ? QLocale().toString(value_, 'f', 1) + QStringLiteral("°C") : QStringLiteral("—");
    QFont f = font();
    f.setPointSizeF(23);
    f.setBold(true);
    QFontMetricsF fm(f);
    if (fm.horizontalAdvance(text) > radius * 1.85) // a three-digit value must not reach the ring
    {
        f.setPointSizeF(19);
        fm = QFontMetricsF(f);
    }
    p.setPen(fg);
    p.setFont(f);
    double tw = fm.horizontalAdvance(text), th = fm.height();
    p.drawText(QRectF(cx - tw / 2.0, cy - th / 2.0 - 8, tw + 2, th), Qt::AlignLeft | Qt::AlignTop, text);
    QFont small = font();
    small.setPointSizeF(10);
    small.setBold(false);
    QFontMetricsF sm(small);
    p.setFont(small);
    double sw = sm.horizontalAdvance(QStringLiteral("CPU"));
    p.drawText(QRectF(cx - sw / 2.0, cy + 15, sw + 2, sm.height()), Qt::AlignLeft | Qt::AlignTop, QStringLiteral("CPU"));
}

// ------------------------------------------------------------------ CoresView
CoresView::CoresView(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CoresView::setData(const QVector<double> &percent, const QVector<unsigned> &mhz)
{
    bool resize = percent.size() != percent_.size();
    percent_ = percent;
    mhz_ = mhz;
    if (resize)
        updateGeometry();
    update();
}

QSize CoresView::sizeHint() const
{
    int n = int(percent_.size());
    int cols = n > 4 ? 2 : 1;
    int rows = std::max(1, (n + cols - 1) / cols);
    return {300, rows * 18 + 8};
}

void CoresView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int n = int(percent_.size());
    if (n <= 0)
        return;
    const QColor fg = ink(this);
    const int cols = n > 4 ? 2 : 1, rows = (n + cols - 1) / cols;
    const double cw = double(width()) / cols;
    p.setFont(pixelFont(this, 10, false));
    for (int i = 0; i < n; ++i)
    {
        int col = i / rows, row = i % rows;
        double x = col * cw + 4, y = row * 18 + 4;
        double bw = std::max(20.0, cw - 105);
        p.setPen(alpha(fg, 0.8));
        drawText(p, QString::number(i), x, y + 10, 0);
        p.fillRect(QRectF(x + 24, y, bw, 12), alpha(fg, 0.15));
        double pc = std::clamp(percent_[i], 0.0, 100.0);
        p.fillRect(QRectF(x + 24, y, bw * pc / 100.0, 12), statusColor(this, pc < 50 ? 0 : pc < 80 ? 1 : 2));
        QString detail = QLocale().toString(pc, 'f', 0) + '%';
        if (i < mhz_.size() && mhz_[i])
            detail += ' ' + QLocale().toString(mhz_[i] / 1000.0, 'f', 1) + QStringLiteral("GHz");
        p.setPen(alpha(fg, 0.8));
        drawText(p, detail, x + 24 + bw + 6, y + 10, 0);
    }
}

// ------------------------------------------------------------------ ProgressDelegate
void ProgressDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    QStyleOptionProgressBar bar;
    bar.rect = option.rect.adjusted(2, 3, -2, -3);
    bar.minimum = 0;
    bar.maximum = 100;
    bar.progress = std::clamp(index.data(Qt::UserRole).toInt(), 0, 100);
    bar.text = index.data(Qt::DisplayRole).toString();
    bar.textVisible = true;
    bar.textAlignment = Qt::AlignCenter;
    bar.state = QStyle::State_Enabled | QStyle::State_Horizontal;
    bar.palette = option.palette;
    bar.fontMetrics = option.fontMetrics;
    const QWidget *w = option.widget;
    QStyle *style = w ? w->style() : QApplication::style();
    if (option.state & QStyle::State_Selected)
        p->fillRect(option.rect, option.palette.highlight());
    style->drawControl(QStyle::CE_ProgressBar, &bar, p, w);
}

// ------------------------------------------------------------------ info grid
QGridLayout *infoGrid(const QStringList &keys, QList<QLabel *> &values, int columns)
{
    auto grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(4);
    grid->setContentsMargins(0, 0, 0, 0);
    values.clear();
    for (int i = 0; i < keys.size(); ++i)
    {
        int col = (i % columns) * 2, row = i / columns;
        auto k = new DimLabel(keys[i]);
        auto v = new QLabel(QStringLiteral("—"));
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        v->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        grid->addWidget(k, row, col, Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(v, row, col + 1, Qt::AlignLeft | Qt::AlignVCenter);
        grid->setColumnStretch(col + 1, 1);
        values << v;
    }
    return grid;
}

// ------------------------------------------------------------------ TabHeader
TabHeader::TabHeader(QWidget *parent) : QFrame(parent), tabs_(new QTabBar)
{
    tabs_->setDrawBase(false);
    tabs_->setExpanding(false);
    tabs_->setIconSize(QSize(16, 16));
    tabs_->setFocusPolicy(Qt::TabFocus);
    layout_ = new QHBoxLayout(this);
    layout_->setContentsMargins(8, 0, 8, 1);
    layout_->setSpacing(4);
    layout_->addWidget(tabs_, 0, Qt::AlignBottom);
    layout_->addStretch(1);
    restyle();
}

void TabHeader::setActionWidget(QWidget *w) { layout_->addWidget(w, 0, Qt::AlignVCenter); }

void TabHeader::restyle()
{
    const QPalette pal = palette();
    const QColor fg = pal.color(QPalette::WindowText), hl = pal.color(QPalette::Highlight);
    // GTK notebook tabs: bold text, 9×22 px padding, an inset accent line under the
    // selected tab and a faint hover background.
    tabs_->setStyleSheet(
        QStringLiteral("QTabBar { background: transparent; }"
                       "QTabBar::tab { background: transparent; border: none; border-bottom: 3px solid transparent;"
                       " padding: 9px 22px 6px 22px; margin: 0; font-weight: bold; color: %1; }"
                       "QTabBar::tab:selected { border-bottom: 3px solid %2; }"
                       "QTabBar::tab:hover:!selected { background: %3; }")
            .arg(fg.name(QColor::HexArgb), hl.name(), alpha(fg, 0.07).name(QColor::HexArgb)));
}

void TabHeader::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange)
        restyle();
    QFrame::changeEvent(e);
}

void TabHeader::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QColor win = palette().color(QPalette::Window), fg = palette().color(QPalette::WindowText);
    // Slightly set apart from the page, as the GTK header, and a 15 % border below it.
    p.fillRect(rect(), mix(win, fg, isDark(palette()) ? 0.04 : 0.07));
    p.fillRect(QRect(0, height() - 1, width(), 1), alpha(fg, 0.15));
}
} // namespace luvarek::monitor
