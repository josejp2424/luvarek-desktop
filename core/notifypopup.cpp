// SPDX-License-Identifier: GPL-3.0-or-later
#include "notifypopup.hpp"
#include "i18n.hpp"
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace luvarek
{
namespace
{
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t);
}
} // namespace

const QList<NotifyThemeName> &notifyThemes()
{
    static const QList<NotifyThemeName> list{
        {"luvarek", LTR_NOOP("Luvarek (desktop theme colours)")},
        {"smoke", LTR_NOOP("Smoke (dark, translucent)")},
        {"bright", LTR_NOOP("Bright")},
        {"essora", LTR_NOOP("Essora")},
        {"retro", LTR_NOOP("Retro")},
        {"contrast", LTR_NOOP("High contrast")},
    };
    return list;
}

NotifyTheme notifyTheme(const QString &key, const QPalette &pal)
{
    NotifyTheme t;
    t.key = key;
    if (key == "smoke")
    {
        t.background = QColor(18, 18, 22);
        t.text = QColor("#f2f2f2");
        t.dim = QColor("#a8a8b0");
        t.border = QColor(255, 255, 255, 40);
        t.accent = QColor("#8ab4f8");
        t.radius = 10;
        return t;
    }
    if (key == "bright")
    {
        t.background = QColor("#fbfbfb");
        t.text = QColor("#1f1f1f");
        t.dim = QColor("#5f6368");
        t.border = QColor("#d0d0d0");
        t.accent = QColor("#3584e4");
        t.radius = 8;
        return t;
    }
    if (key == "essora")
    {
        t.background = QColor("#0f1d17");
        t.text = QColor("#e7f2ec");
        t.dim = QColor("#9fbcae");
        t.border = QColor("#236648");
        t.accent = QColor("#3fa877");
        t.radius = 8;
        t.stripe = true;
        return t;
    }
    if (key == "retro")
    {
        t.background = QColor("#fffbd6");
        t.text = QColor("#000000");
        t.dim = QColor("#4a4a4a");
        t.border = QColor("#000000");
        t.accent = QColor("#000080");
        t.radius = 0;
        t.borderWidth = 2;
        return t;
    }
    if (key == "contrast")
    {
        t.background = QColor("#000000");
        t.text = QColor("#ffffff");
        t.dim = QColor("#ffffff");
        t.border = QColor("#ffd800");
        t.accent = QColor("#ffd800");
        t.radius = 0;
        t.borderWidth = 2;
        return t;
    }
    t.key = "luvarek";
    t.background = pal.color(QPalette::Window);
    t.text = pal.color(QPalette::WindowText);
    t.dim = mix(t.text, t.background, 0.35);
    t.border = mix(t.text, t.background, 0.78);
    t.accent = pal.color(QPalette::Highlight);
    t.radius = 8;
    t.stripe = true;
    return t;
}

QString NotifySettings::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
           "/luvarek/notifications.conf";
}
NotifySettings NotifySettings::read()
{
    NotifySettings n;
    QSettings s(path(), QSettings::IniFormat);
    s.beginGroup("Notifications");
    n.theme = s.value("Theme", n.theme).toString();
    if (std::none_of(notifyThemes().cbegin(), notifyThemes().cend(),
                     [&](const NotifyThemeName &t) { return n.theme == QLatin1String(t.key); }))
        n.theme = "luvarek";
    n.position = s.value("Position", n.position).toString();
    if (!QStringList{"top-right", "top-left", "bottom-right", "bottom-left"}.contains(n.position))
        n.position = "top-right";
    n.showOn = s.value("ShowOn", n.showOn).toString() == "pointer" ? "pointer" : "primary";
    n.timeout = std::clamp(s.value("Timeout", n.timeout).toInt(), 1, 120);
    n.opacity = std::clamp(s.value("Opacity", n.opacity).toInt(), 30, 100);
        n.doNotDisturb = s.value("DoNotDisturb", false).toBool();
    n.scheduled = s.value("Scheduled", false).toBool();
    const QTime from = QTime::fromString(s.value("QuietFrom", "22:00").toString(), "HH:mm"),
                to = QTime::fromString(s.value("QuietTo", "07:00").toString(), "HH:mm");
    if (from.isValid())
        n.quietFrom = from;
    if (to.isValid())
        n.quietTo = to;
    return n;
}
bool NotifySettings::inSchedule(const QTime &now) const
{
    if (!scheduled || quietFrom == quietTo)
        return false;
    // 22:00 → 07:00 crosses midnight; 13:00 → 15:00 does not.
    return quietFrom < quietTo ? now >= quietFrom && now < quietTo : now >= quietFrom || now < quietTo;
}
bool NotifySettings::write() const
{
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSettings s(path(), QSettings::IniFormat);
    s.beginGroup("Notifications");
    s.setValue("Theme", theme);
    s.setValue("Position", position);
    s.setValue("ShowOn", showOn);
    s.setValue("Timeout", timeout);
    s.setValue("Opacity", opacity);
        s.setValue("DoNotDisturb", doNotDisturb);
    s.setValue("Scheduled", scheduled);
    s.setValue("QuietFrom", quietFrom.toString("HH:mm"));
    s.setValue("QuietTo", quietTo.toString("HH:mm"));
    s.endGroup();
    s.sync();
    return s.status() == QSettings::NoError;
}

Qt::WindowFlags NotifyPopup::windowFlags()
{
    return Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
           Qt::WindowDoesNotAcceptFocus;
}

NotifyPopup::NotifyPopup(const NotifyTheme &t, const QString &app, const QIcon &icon,
                         const QString &summary, const QString &body,
                         const QList<QPair<QString, QString>> &actions, QWidget *parent,
                         Qt::WindowFlags flags)
    : QWidget(parent, flags), theme(t)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedWidth(360);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, t.background);
    pal.setColor(QPalette::WindowText, t.text);
    pal.setColor(QPalette::Button, mix(t.background, t.text, 0.12));
    pal.setColor(QPalette::ButtonText, t.text);
    setPalette(pal);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(t.stripe ? 18 : 14, 12, 10, 12);
    row->setSpacing(12);
    if (!icon.isNull())
    {
        auto *image = new QLabel;
        image->setPixmap(icon.pixmap(QSize(40, 40), devicePixelRatioF()));
        image->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        image->setFixedWidth(40);
        row->addWidget(image);
    }
    auto *col = new QVBoxLayout;
    col->setSpacing(3);
    auto plain = [](const QString &text)
    {
        auto *l = new QLabel(text);
        l->setTextFormat(Qt::PlainText); // notification text is untrusted
        l->setWordWrap(true);
        return l;
    };
    auto *top = new QHBoxLayout;
    top->setSpacing(6);
    auto *appLabel = plain(app);
    QFont small = appLabel->font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    appLabel->setFont(small);
    QPalette dim = pal;
    dim.setColor(QPalette::WindowText, t.dim);
    appLabel->setPalette(dim);
    top->addWidget(appLabel, 1);
    auto *close = new QToolButton;
    close->setAutoRaise(true);
    close->setText(QStringLiteral("✕"));
    close->setFocusPolicy(Qt::NoFocus);
    close->setPalette(dim);
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QToolButton::clicked, this, &NotifyPopup::dismissed);
    top->addWidget(close, 0, Qt::AlignTop);
    col->addLayout(top);
    auto *title = plain(summary);
    QFont bold = title->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.05);
    title->setFont(bold);
    col->addWidget(title);
    if (!body.isEmpty())
        col->addWidget(plain(body));
    if (!actions.isEmpty())
    {
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(6);
        buttons->addStretch();
        for (const auto &[key, label] : actions)
        {
            auto *b = new QPushButton(label);
            b->setFocusPolicy(Qt::NoFocus);
            connect(b, &QPushButton::clicked, this, [this, key = key] { emit actionInvoked(key); });
            buttons->addWidget(b);
        }
        col->addSpacing(4);
        col->addLayout(buttons);
    }
    row->addLayout(col, 1);
    adjustSize();
}

void NotifyPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal half = theme.borderWidth / 2.0;
    const QRectF r = QRectF(rect()).adjusted(half, half, -half, -half);
    QPainterPath path;
    path.addRoundedRect(r, theme.radius, theme.radius);
    p.fillPath(path, theme.background);
    if (theme.stripe)
    {
        p.save();
        p.setClipPath(path);
        p.fillRect(QRectF(0, 0, 5, height()), theme.accent);
        p.restore();
    }
    if (theme.borderWidth > 0)
    {
        p.setPen(QPen(theme.border, theme.borderWidth));
        p.drawPath(path);
    }
}
void NotifyPopup::resizeEvent(QResizeEvent *)
{
    // Rounded corners without depending on a compositor: the window is cut to shape.
    if (theme.radius > 0 && isWindow())
    {
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()), theme.radius, theme.radius);
        setMask(QRegion(path.toFillPolygon().toPolygon()));
    }
    else
        clearMask();
}
void NotifyPopup::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        emit activated();
    else if (e->button() == Qt::RightButton)
        emit dismissed();
}
void NotifyPopup::enterEvent(QEnterEvent *)
{
    emit hovered(true);
}
void NotifyPopup::leaveEvent(QEvent *)
{
    emit hovered(false);
}
} // namespace luvarek
