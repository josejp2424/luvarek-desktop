// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.4-39: slider row used for the numeric compositor settings in Luvarek Config.
//   Title ................................ 300 ms
//   ───────────────●──────────────────────────
// Drop-in for the QSpinBox it replaces (value, setValue, setSingleStep, setSuffix), so loading,
// saving and the translated titles stay the same. Colours come from the palette (theme aware).
#pragma once
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPalette>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <cmath>

class ValueSlider final : public QWidget {
    class Bar final : public QSlider {
    public:
        explicit Bar(ValueSlider* owner) : QSlider(Qt::Horizontal), row(owner) {
            setFocusPolicy(Qt::StrongFocus);
            setCursor(Qt::PointingHandCursor);
            setMinimumHeight(24);
            setStyleSheet(QStringLiteral(
                "QSlider::groove:horizontal{height:4px;border-radius:2px;background:palette(mid);}"
                "QSlider::sub-page:horizontal{height:4px;border-radius:2px;background:palette(highlight);}"
                "QSlider::add-page:horizontal{height:4px;border-radius:2px;background:palette(mid);}"
                "QSlider::handle:horizontal{width:18px;height:18px;margin:-7px 0;border-radius:9px;"
                "background:#ffffff;border:1px solid palette(dark);}"
                "QSlider::handle:horizontal:hover{border:2px solid palette(highlight);}"
                "QSlider::handle:horizontal:focus{border:2px solid palette(highlight);}"
                "QSlider::sub-page:horizontal:disabled{background:palette(mid);}"
                "QSlider::handle:horizontal:disabled{background:palette(button);border:1px solid palette(mid);}"));
        }
    protected:
        // The compositor page scrolls: the wheel must not change values by accident.
        void wheelEvent(QWheelEvent* e) override { if (!hasFocus()) { e->ignore(); return; } QSlider::wheelEvent(e); }
        // A click on the track jumps there (then the press continues as a normal drag).
        void mousePressEvent(QMouseEvent* e) override {
            if (e->button() == Qt::LeftButton) {
                QStyleOptionSlider o; initStyleOption(&o);
                const QRect groove = style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderGroove, this);
                const QRect handle = style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, this);
                if (!handle.contains(e->position().toPoint())) {
                    const int span = qMax(1, groove.width() - handle.width());
                    int x = int(e->position().x()) - groove.x() - handle.width() / 2;
                    if (layoutDirection() == Qt::RightToLeft) x = span - x;
                    setValue(row->snap(QStyle::sliderValueFromPosition(minimum(), maximum(), x, span)));
                    // Continue as a drag that starts on the moved handle; passing the original
                    // press would let QSlider apply its own page step on top of the jump.
                    initStyleOption(&o);
                    const QRect moved = style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, this);
                    QMouseEvent press(QEvent::MouseButtonPress, QPointF(moved.center()), e->globalPosition(), e->button(), e->buttons(), e->modifiers());
                    QSlider::mousePressEvent(&press);
                    return;
                }
            }
            QSlider::mousePressEvent(e);
        }
    private:
        ValueSlider* row;
    };

public:
    ValueSlider(int lo, int hi, QWidget* parent = nullptr) : QWidget(parent), bar(new Bar(this)) {
        auto* box = new QVBoxLayout(this); box->setContentsMargins(0, 0, 0, 0); box->setSpacing(2);
        auto* top = new QHBoxLayout; top->setContentsMargins(0, 0, 0, 0);
        title = new QLabel; title->setWordWrap(true);
        shown = new QLabel; QFont bold = shown->font(); bold.setBold(true); shown->setFont(bold);
        shown->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        top->addWidget(title, 1); top->addWidget(shown, 0);
        box->addLayout(top); box->addWidget(bar);
        title->setBuddy(bar);
        bar->setRange(lo, hi);
        // Values only snap to the step while the user drags/clicks; saved values load unchanged.
        connect(bar, &QSlider::sliderMoved, this, [this](int v) { const int s = snap(v); if (s != v) bar->setValue(s); });
        connect(bar, &QSlider::valueChanged, this, [this](int) { refresh(); });
        refresh();
    }
    void setTitle(const QString& text) { title->setText(text); bar->setAccessibleName(text); }
    void setSuffix(const QString& text) { suffix = text; refresh(); }
    void setSingleStep(int n) { step = qMax(1, n); bar->setSingleStep(step); bar->setPageStep(step * 5); }
    void setRange(int lo, int hi) { bar->setRange(lo, hi); }
    void setValue(int v) { bar->setValue(v); refresh(); }
    int value() const { return bar->value(); }
    QSlider* slider() const { return bar; }
    int snap(int v) const {
        if (v >= bar->maximum()) return bar->maximum();
        const int lo = bar->minimum();
        return qBound(lo, lo + int(std::lround(double(v - lo) / step)) * step, bar->maximum());
    }
protected:
    void changeEvent(QEvent* e) override { QWidget::changeEvent(e); if (e->type() == QEvent::EnabledChange) refresh(); }
private:
    void refresh() {
        shown->setText(QLocale().toString(bar->value()) + suffix);
        bar->setToolTip(shown->text());
        // Many themes give disabled text the same colour as normal text: dim it here so a
        // setting that does not apply (its effect is off) is visibly inactive.
        QPalette pal = palette();
        if (!isEnabled()) {
            const QColor fg = palette().color(QPalette::Active, QPalette::WindowText), bg = palette().color(QPalette::Active, QPalette::Window);
            const QColor dim((fg.red() + bg.red()) / 2, (fg.green() + bg.green()) / 2, (fg.blue() + bg.blue()) / 2);
            pal.setColor(QPalette::Disabled, QPalette::WindowText, dim);
        }
        title->setPalette(pal); shown->setPalette(pal);
    }
    Bar* bar;
    QLabel* title = nullptr;
    QLabel* shown = nullptr;
    QString suffix;
    int step = 1;
};
