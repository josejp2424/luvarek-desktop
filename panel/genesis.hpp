// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QWidget>
#include <QPainter>
#include <QTimer>
#include <QElapsedTimer>
#include <QPointer>
#include <QPair>
#include <QScreen>
#include <QWindow>
#include "../core/docksettings.hpp"
#include "dockvisual.hpp"
#include "genesiscapture.hpp"
#include "genesisphysics.hpp"

namespace luvarek {
class Genesis final : public QWidget {
    QList<genesis::Sprite> surfaces, icons;
    QList<QPair<QPointer<QWidget>, qreal>> hosts;
    QElapsedTimer elapsed;
    QTimer timer;
    DockSettings settings;
    bool running = false;
public:
    Genesis(QWidget *dock, QScreen *screen, const DockSettings &d,
            const QList<QWidget*> &groups, const QList<QToolButton*> &buttons,
            const QList<QWidget*> &more={})
        : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::BypassWindowManagerHint |
                           Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput), settings(d)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setScreen(screen);
        setGeometry(screen->geometry());
        for (auto *g : groups)
            genesis::captureGroup(g, buttons, geometry().topLeft(), surfaces, icons);
        if (surfaces.isEmpty()) return;
        auto conceal = [this](QWidget *w) {
            if (!w) return;
            hosts.append({QPointer<QWidget>(w), w->windowOpacity()});
            w->setWindowOpacity(0);
        };
        conceal(dock);
        for (auto *w : more) if (w != dock) conceal(w);
        connect(dock, &QObject::destroyed, this, &QObject::deleteLater);
        connect(&timer, &QTimer::timeout, this, [this] {
            if (elapsed.elapsed() >= settings.genesisDuration * 1000) {
                timer.stop(); hide(); restore(); deleteLater();
            } else update();
        });
        setWindowTitle(QStringLiteral("Luvarek Genesis"));
        elapsed.start(); running = true;
        show(); dockvisual::markBare(this); raise();
        timer.start(16);
    }
    ~Genesis() override { restore(); }
    bool active() const { return running; }
    int surfaceCount() const { return int(surfaces.size()); }
    int iconCount() const { return int(icons.size()); }
private:
    void restore() {
        for (auto &entry : hosts) if (entry.first) entry.first->setWindowOpacity(entry.second);
        hosts.clear(); running = false;
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setRenderHint(QPainter::Antialiasing);
        const double t = std::clamp(elapsed.elapsed() / (settings.genesisDuration * 1000.0), 0.0, 1.0);
        auto draw = [&](const QList<genesis::Sprite> &sprites, bool icon) {
            for (int n=0; n<sprites.size(); ++n) {
                const auto &s = sprites[n];
                const QSizeF size = s.image.deviceIndependentSize();
                const auto pose = genesis::pose(t, icon, n, int(sprites.size()), s.pos.y()+size.height(),
                    height(), settings.genesisGravity, settings.genesisBounce, settings.genesisRotation);
                if (!pose.visible) continue;
                p.save();
                p.translate(QPointF(s.pos) + QPointF(size.width()/2, size.height()/2 + pose.offset));
                p.rotate(pose.rotation);
                p.drawPixmap(QPointF(-size.width()/2, -size.height()/2), s.image);
                p.restore();
            }
        };
        draw(surfaces, false); draw(icons, true);
    }
};
}
