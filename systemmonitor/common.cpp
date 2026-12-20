// SPDX-License-Identifier: GPL-3.0-or-later
#include "monitor.hpp"

#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace luvarek::monitor
{
QSettings &uiSettings()
{
    // ~/.config/luvarek/system-monitor.conf: window size, page and open sections.
    static QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("luvarek"),
                       QStringLiteral("system-monitor"));
    return s;
}

Expander::Expander(const QString &title, const QString &key, QWidget *content, QWidget *parent)
    : QWidget(parent), button_(new QToolButton), content_(content)
{
    auto v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    button_->setText(title);
    button_->setCheckable(true);
    button_->setAutoRaise(true);
    button_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button_->setStyleSheet(QStringLiteral("QToolButton { border: none; padding: 2px 0px; }"));
    bool open = uiSettings().value("expanded/" + key, false).toBool();
    button_->setChecked(open);
    button_->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    content_->setVisible(open);
    v->addWidget(button_, 0, Qt::AlignLeft);
    v->addWidget(content_);
    connect(button_, &QToolButton::toggled, this,
            [this, key](bool on)
            {
                button_->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
                content_->setVisible(on);
                uiSettings().setValue("expanded/" + key, on);
                if (toggled)
                    toggled(on);
            });
}

bool Expander::expanded() const { return button_->isChecked(); }

Spinner::Spinner(QWidget *parent) : QWidget(parent)
{
    setFixedSize(16, 16);
    timer_.setInterval(60);
    connect(&timer_, &QTimer::timeout, this,
            [this]
            {
                angle_ = (angle_ + 30) % 360;
                update();
            });
    hide();
}

void Spinner::start()
{
    show();
    timer_.start();
}

void Spinner::stop()
{
    timer_.stop();
    hide();
}

void Spinner::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(palette().color(QPalette::WindowText), 2, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    p.drawArc(QRectF(2, 2, 12, 12), -angle_ * 16, 270 * 16);
}
} // namespace luvarek::monitor
