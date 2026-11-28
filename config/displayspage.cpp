// SPDX-License-Identifier: GPL-3.0-or-later
#include "displayspage.hpp"
#include "../core/i18n.hpp"
#include "switch.hpp"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QSlider>
#include <QTimeEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace luvarek
{
namespace
{
QString desktopConf()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
           "/luvarek/desktop.conf";
}
QRect rectOf(const display::Output &o)
{
    return QRect(QPoint(o.x, o.y), o.logicalSize());
}
} // namespace

// The screens drawn to scale; drag one to move it. On release it snaps against the
// nearest edge of another screen, so screens always touch, as X needs.
class ArrangementView : public QWidget
{
  public:
    display::Layout *layout = nullptr;
    int selected = -1;
    std::function<void(int)> picked;
    std::function<void()> moved;
    explicit ArrangementView(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(220);
        setMouseTracking(true);
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto pal = palette();
        p.fillRect(rect(), pal.color(QPalette::Base));
        if (!layout)
            return;
        computeScale();
        for (int i = 0; i < layout->size(); ++i)
        {
            const auto &o = (*layout)[i];
            if (!o.connected || !o.enabled || !o.mirrorOf.isEmpty())
                continue;
            QStringList copies; // screens that show the same as this one
            for (const auto &m : *layout)
                if (m.connected && m.enabled && m.mirrorOf == o.name)
                    copies << m.name;
            QRectF r = toView(rectOf(o));
            if (i == dragging)
                r.translate(dragOffset);
            const bool sel = i == selected;
            p.setPen(QPen(sel ? pal.color(QPalette::Highlight) : pal.color(QPalette::Mid),
                          sel ? 3 : 1.5));
            p.setBrush(sel ? pal.color(QPalette::Highlight).darker(sel ? 160 : 100)
                           : pal.color(QPalette::Button));
            p.drawRoundedRect(r.adjusted(2, 2, -2, -2), 6, 6);
            p.setPen(sel ? pal.color(QPalette::HighlightedText) : pal.color(QPalette::ButtonText));
            QFont f = font();
            f.setBold(true);
            p.setFont(f);
            const QString text = (o.label == o.name ? o.name : o.label + "\n" + o.name) +
                                 QStringLiteral("\n%1×%2%3")
                                     .arg(o.current.width)
                                     .arg(o.current.height)
                                     .arg(o.primary ? QStringLiteral("  ★") : QString()) +
                                 (copies.isEmpty() ? QString() : "\n= " + copies.join(", "));
            p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, text);
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const int i = at(e->position());
        if (i < 0)
            return;
        selected = i;
        if (picked)
            picked(i);
        dragging = i;
        pressAt = e->position();
        dragOffset = {};
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (dragging < 0)
            return;
        dragOffset = e->position() - pressAt;
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (dragging < 0)
            return;
        auto &o = (*layout)[dragging];
        const int dx = int(std::lround(dragOffset.x() / scale)),
                  dy = int(std::lround(dragOffset.y() / scale));
        if (dx || dy)
        {
            o.x += dx;
            o.y += dy;
            snap(dragging);
            *layout = display::normalized(*layout);
            if (moved)
                moved();
        }
        dragging = -1;
        dragOffset = {};
        update();
    }

  private:
    double scale = 0.1;
    QPointF origin, pressAt, dragOffset;
    int dragging = -1;
    void computeScale()
    {
        QRect all;
        for (const auto &o : *layout)
            if (o.connected && o.enabled)
                all = all.united(rectOf(o));
        if (all.isEmpty())
            all = QRect(0, 0, 1920, 1080);
        const double sx = (width() - 40.0) / all.width(), sy = (height() - 40.0) / all.height();
        scale = std::max(0.01, std::min(sx, sy));
        origin = QPointF((width() - all.width() * scale) / 2 - all.x() * scale,
                         (height() - all.height() * scale) / 2 - all.y() * scale);
    }
    QRectF toView(const QRect &r) const
    {
        return QRectF(origin.x() + r.x() * scale, origin.y() + r.y() * scale, r.width() * scale,
                      r.height() * scale);
    }
    int at(const QPointF &p)
    {
        computeScale();
        for (int i = layout->size() - 1; i >= 0; --i)
        {
            const auto &o = (*layout)[i];
            if (o.connected && o.enabled && o.mirrorOf.isEmpty() && toView(rectOf(o)).contains(p))
                return i;
        }
        return -1;
    }
    // Put screen i against the closest side of another screen, keeping its other
    // coordinate where it was dropped (pulled to align when it is near).
    void snap(int i)
    {
        auto &o = (*layout)[i];
        const QRect me = rectOf(o);
        long best = -1;
        QPoint target = me.topLeft();
        for (int j = 0; j < layout->size(); ++j)
        {
            const auto &n = (*layout)[j];
            if (j == i || !n.connected || !n.enabled || !n.mirrorOf.isEmpty())
                continue;
            const QRect r = rectOf(n);
            auto alignY = [&](int y)
            {
                for (int edge : {r.top(), r.bottom() + 1 - me.height()})
                    if (std::abs(y - edge) < 80)
                        return edge;
                return std::clamp(y, r.top() - me.height() + 1, r.bottom());
            };
            auto alignX = [&](int x)
            {
                for (int edge : {r.left(), r.right() + 1 - me.width()})
                    if (std::abs(x - edge) < 80)
                        return edge;
                return std::clamp(x, r.left() - me.width() + 1, r.right());
            };
            const QPoint candidates[] = {{r.right() + 1, alignY(me.top())},
                                         {r.left() - me.width(), alignY(me.top())},
                                         {alignX(me.left()), r.bottom() + 1},
                                         {alignX(me.left()), r.top() - me.height()}};
            for (const auto &c : candidates)
            {
                const QRect moved(c, me.size());
                bool overlaps = false;
                for (int k = 0; k < layout->size(); ++k)
                    if (k != i && (*layout)[k].connected && (*layout)[k].enabled &&
                        (*layout)[k].mirrorOf.isEmpty() && moved.intersects(rectOf((*layout)[k])))
                        overlaps = true;
                if (overlaps)
                    continue;
                const long d = long(c.x() - me.x()) * (c.x() - me.x()) +
                               long(c.y() - me.y()) * (c.y() - me.y());
                if (best < 0 || d < best)
                {
                    best = d;
                    target = c;
                }
            }
        }
        o.x = target.x();
        o.y = target.y();
    }
};

DisplaysPage::DisplaysPage(QWidget *parent) : ExtraPage(parent)
{
    if (const int s = qEnvironmentVariableIntValue("LUVAREK_DISPLAY_CONFIRM_SECONDS"); s > 0)
        confirmSeconds = s; // tests
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    auto *intro = new QLabel(
        luvarek::ltr("Drag the screens to arrange them. Luvarek remembers the setup for each set of "
          "monitors and applies it when you connect them again."));
    intro->setWordWrap(true);
    intro->setObjectName("note");
    box->addWidget(intro);
    view = new ArrangementView;
    view->layout = &layout;
    view->picked = [this](int i) { select(i); };
    view->moved = [this] { view->update(); };
    box->addWidget(view, 1);
    auto *form = new QFormLayout;
    screen = new QComboBox;
    enabled = new QCheckBox(luvarek::ltr("On"));
    primary = new QCheckBox(luvarek::ltr("Primary screen (panel and new windows)"));
    resolution = new QComboBox;
    refresh = new QComboBox;
    rotation = new QComboBox;
    rotation->addItem(luvarek::ltr("Normal"), "normal");
    rotation->addItem(luvarek::ltr("90° to the left"), "left");
    rotation->addItem(luvarek::ltr("Upside down"), "inverted");
    rotation->addItem(luvarek::ltr("90° to the right"), "right");
    form->addRow(luvarek::ltr("Screen"), screen);
    form->addRow(QString(), enabled);
    form->addRow(QString(), primary);
    form->addRow(luvarek::ltr("Resolution"), resolution);
    form->addRow(luvarek::ltr("Refresh rate"), refresh);
    form->addRow(luvarek::ltr("Rotation"), rotation);
    // dev28-fix1
    mirror = new QComboBox;
    form->addRow(luvarek::ltr("Shows"), mirror);
    reflect = new QComboBox;
    reflect->addItem(luvarek::ltr("Normal"), "normal");
    reflect->addItem(luvarek::ltr("Mirrored left–right"), "x");
    reflect->addItem(luvarek::ltr("Mirrored top–bottom"), "y");
    reflect->addItem(luvarek::ltr("Both"), "xy");
    form->addRow(luvarek::ltr("Reflection"), reflect);
    size = new QComboBox;
    size->addItem(luvarek::ltr("As the scale (sharp)"), 0);
    for (int v : {100, 125, 150, 175, 200})
        size->addItem(QStringLiteral("%1 %").arg(v), v);
    size->setToolTip(luvarek::ltr("For screens of different density: how big things look on this one. "
                       "Other than the scale it is drawn larger or smaller and resized, so it "
                       "looks a little less sharp."));
    form->addRow(luvarek::ltr("Size on this screen"), size);
    auto *all = new QLabel(luvarek::ltr("All screens"));
    QFont bold = all->font();
    bold.setBold(true);
    all->setFont(bold);
    all->setContentsMargins(0, 10, 0, 0);
    form->addRow(all);
    scale = new QComboBox;
    for (int s : {100, 125, 150, 175, 200})
        scale->addItem(QStringLiteral("%1 %").arg(s), s);
    scale->setToolTip(
        luvarek::ltr("Size of text and controls on every screen. Programs opened afterwards use it."));
    form->addRow(luvarek::ltr("Scale"), scale);
    policy = new QComboBox;
    policy->addItem(luvarek::ltr("Extend the desktop to it"), "extend");
    policy->addItem(luvarek::ltr("Show the same as the primary"), "mirror");
    policy->addItem(luvarek::ltr("Do nothing"), "none");
        form->addRow(luvarek::ltr("New monitor connected"), policy);
    // dev29: night light.
    auto *nightTitle = new QLabel(luvarek::ltr("Night light"));
    nightTitle->setFont(bold);
    nightTitle->setContentsMargins(0, 10, 0, 0);
    form->addRow(nightTitle);
    night = new QCheckBox(luvarek::ltr("Warmer colours to rest the eyes"));
    form->addRow(QString(), night);
    nightMode = new QComboBox;
    nightMode->addItem(luvarek::ltr("By schedule"), "schedule");
    nightMode->addItem(luvarek::ltr("Always"), "always");
    form->addRow(luvarek::ltr("When"), nightMode);
    auto *timeRow = new QHBoxLayout;
    nightFrom = new QTimeEdit;
    nightTo = new QTimeEdit;
    for (auto *e : {nightFrom, nightTo})
        e->setDisplayFormat("HH:mm");
    timeRow->addWidget(nightFrom);
    timeRow->addWidget(new QLabel(luvarek::ltr("to")));
    timeRow->addWidget(nightTo);
    timeRow->addStretch();
    form->addRow(luvarek::ltr("From"), timeRow);
    auto *tempRow = new QHBoxLayout;
    nightTemp = new QSlider(Qt::Horizontal);
    nightTemp->setRange(25, 60); // ×100 K
    nightTemp->setInvertedAppearance(true); // warmer to the right, as people expect
    nightValue = new QLabel;
    nightValue->setMinimumWidth(70);
    nightTry = new QPushButton(luvarek::ltr("Try 5 s"));
    tempRow->addWidget(new QLabel(luvarek::ltr("Cooler")));
    tempRow->addWidget(nightTemp, 1);
    tempRow->addWidget(new QLabel(luvarek::ltr("Warmer")));
    tempRow->addWidget(nightValue);
    tempRow->addWidget(nightTry);
    form->addRow(luvarek::ltr("Warmth"), tempRow);
    auto syncNight = [this] {
        nightValue->setText(QStringLiteral("%1 K").arg(nightTemp->value() * 100));
        const bool on = night->isChecked();
        for (QWidget *w : std::initializer_list<QWidget *>{nightMode, nightTemp, nightTry})
            w->setEnabled(on);
        nightFrom->setEnabled(on && nightMode->currentData() == "schedule");
        nightTo->setEnabled(nightFrom->isEnabled());
    };
    connect(night, &QCheckBox::toggled, this, syncNight);
    connect(nightMode, &QComboBox::currentIndexChanged, this, syncNight);
    connect(nightTemp, &QSlider::valueChanged, this, syncNight);
    connect(nightTry, &QPushButton::clicked, this, [this] {
        // Shows the warmth for a moment, then what the daemon has set for now.
        if (!display::setTemperature(nightTemp->value() * 100))
        {
            note->setText(luvarek::ltr("This screen does not accept colour changes."));
            return;
        }
        nightTry->setEnabled(false);
        QTimer::singleShot(5000, this, [this] {
            display::setTemperature(display::nightTemperature(display::NightLight::read(), QTime::currentTime()));
            nightTry->setEnabled(night->isChecked());
        });
    });
    box->addLayout(form);
    note = new QLabel;
    note->setWordWrap(true);
    box->addWidget(note);
    auto *buttons = new QHBoxLayout;
    auto *detect = new QPushButton(luvarek::ltr("Detect screens"));
    identifyButton = new QPushButton(luvarek::ltr("Identify"));
    autoButton = new QPushButton(luvarek::ltr("Automatic"));
    autoButton->setToolTip(
        luvarek::ltr("This screen at its recommended mode, not turned, mirrored or scaled."));
    mirrorAll = new QPushButton(luvarek::ltr("Mirror all"));
    extendAll = new QPushButton(luvarek::ltr("Extend all"));
    buttons->addWidget(detect);
    buttons->addWidget(identifyButton);
    buttons->addWidget(autoButton);
    buttons->addStretch();
    buttons->addWidget(mirrorAll);
    buttons->addWidget(extendAll);
    box->addLayout(buttons);

    connect(screen, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (!filling)
                    select(screen->currentData().toInt());
            });
    connect(enabled, &QCheckBox::toggled, this,
            [this](bool on)
            {
                if (filling || selected < 0)
                    return;
                auto &o = layout[selected];
                o.enabled = on;
                if (on)
                {
                    // Switched on: to the right of the others, at its usual mode.
                    if (o.current.width == 0)
                        o.current = o.preferred;
                    int right = 0;
                    for (int i = 0; i < layout.size(); ++i)
                        if (i != selected && layout[i].connected && layout[i].enabled)
                            right = std::max(right, layout[i].x + layout[i].logicalSize().width());
                    o.x = right;
                    o.y = 0;
                }
                else
                {
                    // Screens that showed this one now stand on their own, to the right.
                    for (int i = 0; i < layout.size(); ++i)
                        if (layout[i].mirrorOf == o.name)
                            setMirror(i, QString());
                    o.mirrorOf.clear();
                    o.scaleFrom = QSize();
                }
                relayout();
                fillMirrorChoices();
            });
    connect(primary, &QCheckBox::toggled, this,
            [this](bool on)
            {
                if (filling || selected < 0)
                    return;
                for (int i = 0; i < layout.size(); ++i)
                    layout[i].primary = on && i == selected;
                // The primary of two mirrored screens is the one shown: swap them.
                auto &o = layout[selected];
                if (on && !o.mirrorOf.isEmpty())
                {
                    const QString main = o.mirrorOf;
                    for (auto &m : layout)
                        if (m.mirrorOf == main || m.name == main)
                        {
                            m.mirrorOf = o.name;
                            m.scaleFrom = QSize();
                        }
                    o.mirrorOf.clear();
                    o.scaleFrom = QSize();
                }
                relayout();
                select(selected);
            });
    connect(resolution, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (filling || selected < 0)
                    return;
                const QSize s = resolution->currentData().toSize();
                auto &o = layout[selected];
                for (const auto &m : o.modes)
                    if (m.width == s.width() && m.height == s.height())
                    {
                        o.current = m; // the highest rate for that size (modes are sorted)
                        break;
                    }
                fillModes();
                layout = display::normalized(layout);
                view->update();
            });
    connect(refresh, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (filling || selected < 0)
                    return;
                layout[selected].current.refresh = refresh->currentData().toDouble();
            });
    connect(rotation, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (filling || selected < 0)
                    return;
                layout[selected].rotation = rotation->currentData().toString();
                layout = display::normalized(layout);
                view->update();
            });
    connect(mirror, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (!filling && selected >= 0)
                    setMirror(selected, mirror->currentData().toString());
            });
    connect(reflect, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (filling || selected < 0)
                    return;
                layout[selected].reflect = reflect->currentData().toString();
                view->update();
            });
    connect(size, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (filling || selected < 0)
                    return;
                layout[selected].size = size->currentData().toInt();
                relayout();
            });
    connect(scale, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (!filling)
                    relayout();
            });
    connect(autoButton, &QPushButton::clicked, this,
            [this]
            {
                if (selected < 0)
                    return;
                display::automatic(layout[selected]);
                relayout();
                select(selected);
            });
    connect(mirrorAll, &QPushButton::clicked, this,
            [this]
            {
                layout = display::mirroredAll(layout);
                relayout();
                select(display::primaryIndex(layout));
                note->setText(luvarek::ltr("Press Apply to try it."));
            });
    connect(extendAll, &QPushButton::clicked, this,
            [this]
            {
                layout = display::extendedAll(layout);
                relayout();
                select(display::primaryIndex(layout));
                note->setText(luvarek::ltr("Press Apply to try it."));
            });
    connect(detect, &QPushButton::clicked, this, [this] { load(); });
    connect(identifyButton, &QPushButton::clicked, this, [this] { identify(); });
}

void DisplaysPage::load()
{
    QString error;
    layout = display::query(&error);
    // A scaled screen: its "size" back from the factor and the global scale.
    for (auto &o : layout)
        o.size = std::abs(o.scale - 1.0) < 0.01
                     ? 0
                     : int(std::lround(display::scalePercent() / o.scale));
    original = layout;
    QSettings conf(desktopConf(), QSettings::IniFormat);
        savedScale = display::scalePercent();
    savedPolicy = display::newScreenPolicy();
    {
        const auto n = display::NightLight::read();
        night->setChecked(n.enabled);
        nightMode->setCurrentIndex(std::max(0, nightMode->findData(n.mode)));
        nightTemp->setValue(n.temperature / 100);
        nightFrom->setTime(n.from);
        nightTo->setTime(n.to);
        nightValue->setText(QStringLiteral("%1 K").arg(n.temperature));
        night->toggled(n.enabled); // enable the controls to match
    }
    filling = true;
    scale->setCurrentIndex(std::max(0, scale->findData(savedScale)));
    policy->setCurrentIndex(std::max(0, policy->findData(savedPolicy)));
    screen->clear();
    for (int i = 0; i < layout.size(); ++i)
        if (layout[i].connected)
            screen->addItem(layout[i].label == layout[i].name
                                ? layout[i].name
                                : layout[i].label + " (" + layout[i].name + ")",
                            i);
    filling = false;
    const bool ok = !layout.isEmpty();
    for (QWidget *w : std::initializer_list<QWidget *>{
             screen, enabled, primary, resolution, refresh, rotation, identifyButton, mirror,
             reflect, size, autoButton, mirrorAll, extendAll})
        w->setEnabled(ok);
    note->setText(ok ? QString()
                     : luvarek::ltr("Screens cannot be read here: ") +
                           error);
    if (ok && QStandardPaths::findExecutable("xrandr").isEmpty())
        note->setText(luvarek::ltr("xrandr is not installed (package x11-xserver-utils): screens can be shown but not "
            "changed."));
    const int p = display::primaryIndex(layout);
    select(p >= 0 ? p : (screen->count() ? screen->itemData(0).toInt() : -1));
}

void DisplaysPage::select(int index)
{
    selected = index;
    view->selected = index;
    view->update();
    if (index < 0 || index >= layout.size())
        return;
    filling = true;
    const auto &o = layout[index];
    screen->setCurrentIndex(std::max(0, screen->findData(index)));
    enabled->setChecked(o.enabled);
    primary->setChecked(o.primary);
    rotation->setCurrentIndex(std::max(0, rotation->findData(o.rotation)));
    reflect->setCurrentIndex(std::max(0, reflect->findData(o.reflect)));
    // A size of its own makes no sense for a mirror: it takes the other screen's picture.
    size->setCurrentIndex(std::max(0, size->findData(o.size)));
    size->setEnabled(o.mirrorOf.isEmpty() && o.enabled);
    filling = false;
    fillModes();
    fillMirrorChoices();
}

void DisplaysPage::fillMirrorChoices()
{
    if (selected < 0)
        return;
    filling = true;
    mirror->clear();
    mirror->addItem(luvarek::ltr("Its own part of the desktop"), QString());
    const auto &o = layout[selected];
    for (const auto &other : layout)
        if (other.name != o.name && other.connected && other.enabled && other.mirrorOf.isEmpty())
            mirror->addItem(luvarek::ltr("The same as %1")
                                .arg(other.label == other.name
                                         ? other.name
                                         : other.label + " (" + other.name + ")"),
                            other.name);
    mirror->setCurrentIndex(std::max(0, mirror->findData(o.mirrorOf)));
    mirror->setEnabled(o.enabled && mirror->count() > 1);
    filling = false;
}

void DisplaysPage::setMirror(int index, const QString &target)
{
    auto &o = layout[index];
    if (target.isEmpty())
    {
        if (o.mirrorOf.isEmpty())
            return;
        o.mirrorOf.clear();
        o.scaleFrom = QSize();
        int right = 0;
        for (int i = 0; i < layout.size(); ++i)
            if (i != index && layout[i].connected && layout[i].enabled &&
                layout[i].mirrorOf.isEmpty())
                right = std::max(right, layout[i].x + layout[i].logicalSize().width());
        o.x = right;
        o.y = 0;
    }
    else
    {
        const display::Output *main = nullptr;
        for (const auto &m : layout)
            if (m.name == target)
                main = &m;
        if (!main)
            return;
        const QSize shown = main->logicalSize();
        // Screens that showed this one now show the new target.
        for (auto &m : layout)
            if (m.mirrorOf == o.name)
                m.mirrorOf = target;
        o.mirrorOf = target;
        o.size = 0;
        o.scale = 1.0;
        o.scaleFrom = QSize();
        // The same size when this monitor has it (sharp), else scaled to fit.
        auto same =
            std::find_if(o.modes.begin(), o.modes.end(), [&](const display::Mode &m)
                         { return m.width == shown.width() && m.height == shown.height(); });
        if (same != o.modes.end())
            o.current = *same;
        else
            o.scaleFrom = shown;
        if (o.primary)
        {
            o.primary = false;
            for (auto &m : layout)
                if (m.name == target)
                    m.primary = true;
        }
    }
    relayout();
    if (index == selected)
    {
        select(selected);
    }
}

void DisplaysPage::relayout()
{
    layout = display::normalized(display::withScales(layout, scale->currentData().toInt()));
    view->update();
}

void DisplaysPage::fillModes()
{
    if (selected < 0)
        return;
    const auto &o = layout[selected];
    filling = true;
    resolution->clear();
    QList<QSize> sizes;
    for (const auto &m : o.modes)
        if (!sizes.contains(QSize(m.width, m.height)))
            sizes << QSize(m.width, m.height);
    for (const auto &s : sizes)
    {
        const bool best = o.preferred.width == s.width() && o.preferred.height == s.height();
        resolution->addItem(QStringLiteral("%1 × %2").arg(s.width()).arg(s.height()) +
                                (best ? luvarek::ltr("  (recommended)") : QString()),
                            s);
    }
    resolution->setCurrentIndex(
        std::max(0, resolution->findData(QSize(o.current.width, o.current.height))));
    refresh->clear();
    for (const auto &m : o.modes)
        if (m.sameSize(o.current))
            refresh->addItem(m.refresh > 0 ? QStringLiteral("%1 Hz").arg(m.refresh, 0, 'f', 2)
                                           : luvarek::ltr("Automatic","refresh rate"),
                             m.refresh);
    int r = 0;
    for (int i = 0; i < refresh->count(); ++i)
        if (qAbs(refresh->itemData(i).toDouble() - o.current.refresh) < 0.05)
            r = i;
    refresh->setCurrentIndex(r);
    filling = false;
}

void DisplaysPage::identify()
{
    for (const auto &o : layout)
    {
        if (!o.connected || !o.enabled)
            continue;
        auto *label = new QLabel(o.label + "\n" + o.name);
        label->setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        label->setAttribute(Qt::WA_DeleteOnClose);
        label->setAlignment(Qt::AlignCenter);
        QFont f = label->font();
        f.setPointSize(28);
        f.setBold(true);
        label->setFont(f);
        label->setMargin(30);
        label->adjustSize();
        const QRect r = rectOf(o);
        label->move(r.center() - QPoint(label->width() / 2, label->height() / 2));
        label->show();
        QTimer::singleShot(3000, label, &QWidget::close);
    }
}

bool DisplaysPage::confirmKeep()
{
    QMessageBox box(QMessageBox::Question, luvarek::ltr("Screens"), QString(),
                    QMessageBox::NoButton, this);
    auto *keep = box.addButton(luvarek::ltr("Keep"), QMessageBox::AcceptRole);
    box.addButton(luvarek::ltr("Go back"), QMessageBox::RejectRole);
    box.setDefaultButton(keep);
    int left = confirmSeconds;
    auto text = [&]
    {
        box.setText(luvarek::ltr("Keep this screen setup? Going back in %1 s.")
                        .arg(left));
    };
    text();
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &box,
                     [&]
                     {
                         if (--left <= 0)
                             box.reject();
                         else
                             text();
                     });
    tick.start(1000);
    box.exec();
    return box.clickedButton() == keep;
}

bool DisplaysPage::save(QString *error)
{
        {
        auto n = display::NightLight::read();
        n.enabled = night->isChecked();
        n.mode = nightMode->currentData().toString();
        n.temperature = nightTemp->value() * 100;
        n.from = nightFrom->time();
        n.to = nightTo->time();
        n.write(); // luvarek-settingsd follows desktop.conf
    }
    const int newScale = scale->currentData().toInt();
    const QString newPolicy = policy->currentData().toString();
    if (newScale != savedScale || newPolicy != savedPolicy)
    {
        QSettings conf(desktopConf(), QSettings::IniFormat);
        conf.setValue("Display/Scale", newScale);
        conf.setValue("Display/NewScreens", newPolicy);
        conf.sync();
        if (newScale != savedScale)
            display::applyScale(newScale);
        savedScale = newScale;
        savedPolicy = newPolicy;
    }
    layout = display::normalized(display::withScales(layout, newScale));
    if (layout.isEmpty() || display::sameSetup(layout, original))
        return true;
    if (display::primaryIndex(layout) < 0)
    {
        if (error)
            *error = luvarek::ltr("At least one screen has to stay on.");
        return false;
    }
    QString applyError;
    if (!display::apply(display::normalized(layout), &applyError))
    {
        display::apply(original);
        if (error)
            *error =
                luvarek::ltr("The screens could not be changed: ") +
                applyError;
        load();
        return false;
    }
    if (!confirmKeep())
    {
        display::apply(original);
        load();
        if (error)
            *error = luvarek::ltr("Back to the previous screen setup.");
        return false;
    }
    const auto now = display::query();
    QString saveError;
    if (!display::saveProfile(display::profileKey(now), now, &saveError) && error)
    {
        *error = saveError;
        return false;
    }
    load();
    return true;
}
} // namespace luvarek
