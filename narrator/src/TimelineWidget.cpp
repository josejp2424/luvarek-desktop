// SPDX-License-Identifier: GPL-3.0-or-later
#include "TimelineWidget.h"
#include "MediaTools.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>
#include <QFileInfo>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
constexpr int kRulerH = 18;
constexpr int kTrackPad = 5;
constexpr int kVideoTrackH = 27;
constexpr qint64 kSnapMs = 100;
const QColor kOverlap(0xD9, 0x4A, 0x4A);
const QColor kPastEnd(0xE0, 0x8A, 0x1E);
const QColor kPlayhead(0xFF, 0x4D, 0x4D);
} // namespace

TimelineWidget::TimelineWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(QString());
    m_waveProcess = new QProcess(this);
    m_waveTimeout = new QTimer(this);
    m_waveTimeout->setSingleShot(true);
    connect(m_waveProcess, &QProcess::readyReadStandardOutput, this, [this] {
        m_waveData += m_waveProcess->readAllStandardOutput();
        // Bound memory even for an unusually long or malformed clip.
        if (m_waveData.size() > 16 * 1024 * 1024) m_waveProcess->kill();
    });
    connect(m_waveProcess, &QProcess::readyReadStandardError, this, [this] {m_waveProcess->readAllStandardError();});
    connect(m_waveProcess, qOverload<int,QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus st){finishWaveform(code == 0 && st == QProcess::NormalExit);});
    connect(m_waveProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e){
        if (e == QProcess::FailedToStart) finishWaveform(false);
    });
    connect(m_waveTimeout, &QTimer::timeout, m_waveProcess, &QProcess::kill);
}

QSize TimelineWidget::sizeHint() const { return {600, 112}; }
QSize TimelineWidget::minimumSizeHint() const { return {180, 100}; }

void TimelineWidget::clearWaveforms()
{
    m_waveQueue.clear(); m_peaks.clear(); m_waveFile.clear(); m_waveTimeout->stop();
    if (m_waveProcess->state() != QProcess::NotRunning) m_waveProcess->kill();
    update();
}

void TimelineWidget::nextWaveform()
{
    if (!m_waveFile.isEmpty() || m_waveQueue.isEmpty() || m_waveProcess->state() != QProcess::NotRunning) return;
    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) { m_waveQueue.clear(); return; }
    m_waveFile = m_waveQueue.dequeue();
    m_waveData.clear();
    // Decode actual samples asynchronously. One process at a time, no fake waveform.
    m_waveProcess->start(ffmpeg, {"-v", "error", "-nostdin", "-i", m_waveFile,
        "-vn", "-ac", "1", "-ar", "2000", "-f", "s16le", "pipe:1"});
    m_waveTimeout->start(30000);
}

void TimelineWidget::finishWaveform(bool ok)
{
    if (m_waveFile.isEmpty()) { QTimer::singleShot(0, this, &TimelineWidget::nextWaveform); return; }
    m_waveTimeout->stop();
    m_waveData += m_waveProcess->readAllStandardOutput();
    QVector<float> peaks;
    const qsizetype count = m_waveData.size() / 2;
    if (ok && count > 0) {
        const qsizetype bins = std::min<qsizetype>(512, count);
        peaks.resize(bins);
        const auto *bytes = reinterpret_cast<const uchar *>(m_waveData.constData());
        for (qsizetype i = 0; i < bins; ++i) {
            int peak = 0;
            for (qsizetype j = i * count / bins; j < (i + 1) * count / bins; ++j)
                peak = std::max(peak, std::abs(int(qFromLittleEndian<qint16>(bytes + 2*j))));
            peaks[i] = peak / 32768.0f;
        }
    }
    // A failed decode is cached too, until the user clears the voice cache.
    if (m_peaks.size() >= 2048) m_peaks.clear();
    m_peaks.insert(m_waveFile, peaks);
    m_waveFile.clear(); m_waveData.clear();
    update();
    QTimer::singleShot(0, this, &TimelineWidget::nextWaveform);
}

void TimelineWidget::zoomBy(double factor)
{
    const double fit = double(totalMs()) / std::max(1, width());
    const double old = m_msPerPx > 0 ? m_msPerPx : fit;
    const double next = std::clamp(old / factor, std::min(1.0, fit), fit);
    if (next >= fit) { zoomToFit(); return; }
    const double center = m_viewStartMs + width() * old / 2;
    m_msPerPx = next;
    m_viewStartMs = center - width() * next / 2;
    clampView(); update();
}

qint64 TimelineWidget::totalMs() const
{
    qint64 t = m_durationMs;
    for (const TimelineItem &it : m_items)
        t = std::max(t, it.startMs + it.durationMs);
    return std::max<qint64>(t, 10000);
}

void TimelineWidget::setDuration(qint64 ms)
{
    m_durationMs = std::max<qint64>(0, ms);
    clampView();
    update();
}

void TimelineWidget::setItems(const QList<TimelineItem> &items)
{
    if (m_drag == Drag::Item)
        m_drag = Drag::None;
    m_items = items;
    m_waveQueue.clear();
    for (const auto &item : items) {
        const QString &path = item.audioPath;
        if (!path.isEmpty() && path != m_waveFile && !m_peaks.contains(path) && !m_waveQueue.contains(path))
            m_waveQueue.enqueue(path);
    }
    nextWaveform();
    clampView();
    update();
}

void TimelineWidget::setSelectedId(int id)
{
    m_selectedId = id;
    update();
}

void TimelineWidget::zoomToFit()
{
    m_msPerPx = 0.0;
    m_viewStartMs = 0.0;
    update();
}

void TimelineWidget::setPosition(qint64 ms, bool follow)
{
    m_positionMs = ms;
    if (follow && m_msPerPx > 0.0) {
        const double viewMs = width() * m_msPerPx;
        if (ms < m_viewStartMs || ms > m_viewStartMs + viewMs * 0.95) {
            m_viewStartMs = ms - viewMs * 0.1;
            clampView();
        }
    }
    update();
}

void TimelineWidget::clampView()
{
    if (m_msPerPx <= 0.0) {
        m_viewStartMs = 0.0;
        return;
    }
    const double fitMsPerPx = static_cast<double>(totalMs()) / std::max(1, width());
    if (m_msPerPx >= fitMsPerPx) {
        m_msPerPx = 0.0;
        m_viewStartMs = 0.0;
        return;
    }
    const double maxStart = totalMs() - width() * m_msPerPx;
    m_viewStartMs = std::clamp(m_viewStartMs, 0.0, std::max(0.0, maxStart));
}

double TimelineWidget::msToX(qint64 ms) const
{
    const double mpp = m_msPerPx > 0.0 ? m_msPerPx : static_cast<double>(totalMs()) / std::max(1, width());
    return (ms - m_viewStartMs) / mpp;
}

qint64 TimelineWidget::xToMs(double x) const
{
    const double mpp = m_msPerPx > 0.0 ? m_msPerPx : static_cast<double>(totalMs()) / std::max(1, width());
    return static_cast<qint64>(m_viewStartMs + x * mpp);
}

QRectF TimelineWidget::itemRect(const TimelineItem &it) const
{
    const double x0 = msToX(it.startMs);
    const double x1 = std::max(x0 + 4.0, msToX(it.startMs + it.durationMs));
    return QRectF(x0, kRulerH + kVideoTrackH + kTrackPad, x1 - x0, height() - kRulerH - kVideoTrackH - 2 * kTrackPad);
}

int TimelineWidget::itemAt(const QPoint &p) const
{
    // De atrás para adelante: el último dibujado está arriba
    for (int i = m_items.size() - 1; i >= 0; --i)
        if (itemRect(m_items.at(i)).contains(p))
            return i;
    return -1;
}

void TimelineWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();
    const QRect r = rect();

    const QColor kAccent = pal.color(QPalette::Highlight);
    const QColor accentText = pal.color(QPalette::HighlightedText);
    p.fillRect(r, pal.color(QPalette::Base));
    p.fillRect(QRect(0, 0, r.width(), kRulerH), pal.color(QPalette::Window));

    // Zona fuera del video (si hay narración que se pasa del final)
    if (m_durationMs > 0) {
        const double xe = msToX(m_durationMs);
        if (xe < r.width())
            p.fillRect(QRectF(xe, kRulerH, r.width() - xe, r.height() - kRulerH),
                       QColor(kPastEnd.red(), kPastEnd.green(), kPastEnd.blue(), 30));
    }

    // Regla con marcas adaptativas
    const double mpp = m_msPerPx > 0.0 ? m_msPerPx : static_cast<double>(totalMs()) / std::max(1, r.width());
    static const qint64 steps[] = {100, 250, 500, 1000, 2000, 5000, 10000, 15000, 30000, 60000, 120000, 300000, 600000};
    qint64 step = steps[std::size(steps) - 1];
    for (qint64 s : steps) {
        if (s / mpp >= 70.0) {
            step = s;
            break;
        }
    }
    QFont small = font();
    small.setPointSizeF(std::max(6.5, small.pointSizeF() * 0.8));
    p.setFont(small);
    p.setPen(pal.color(QPalette::Mid));
    const qint64 first = (static_cast<qint64>(m_viewStartMs) / step) * step;
    const qint64 last = xToMs(r.width());
    for (qint64 t = first; t <= last; t += step) {
        const double x = msToX(t);
        p.setPen(pal.color(QPalette::Mid));
        p.drawLine(QPointF(x, kRulerH - 6), QPointF(x, kRulerH));
        p.setPen(QColor(pal.color(QPalette::Mid).red(), pal.color(QPalette::Mid).green(),
                        pal.color(QPalette::Mid).blue(), 60));
        p.drawLine(QPointF(x, kRulerH), QPointF(x, r.height()));
        p.setPen(pal.color(QPalette::WindowText));
        QString label = MediaTools::formatClock(t);
        if (step >= 1000)
            label.chop(2); // sin décimas cuando el paso es ≥ 1 s
        p.drawText(QPointF(x + 3, kRulerH - 5), label);
    }

    if (m_durationMs > 0) {
        const QRectF video(msToX(0), kRulerH+3, msToX(m_durationMs)-msToX(0), kVideoTrackH-6);
        p.setPen(Qt::NoPen); p.setBrush(pal.color(QPalette::Mid));
        p.drawRoundedRect(video, 4, 4);
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(video.intersected(QRectF(r)).adjusted(5,0,-5,0), Qt::AlignVCenter | Qt::AlignLeft, tr("Original video"));
    }
    // Bloques de narración
    for (int i = 0; i < m_items.size(); ++i) {
        TimelineItem it = m_items.at(i);
        if (m_drag == Drag::Item && i == m_dragIndex && m_dragMoved)
            it.startMs = m_dragStartMs;
        const QRectF br = itemRect(it);
        if (br.right() < 0 || br.left() > r.width())
            continue;

        QColor fill = kAccent;
        fill.setAlpha(it.estimated ? 90 : 200);
        QPainterPath path;
        path.addRoundedRect(br, 4, 4);
        p.fillPath(path, fill);

        // Parte que pisa al siguiente segmento / pasa el final
        if (it.overlapMs > 0) {
            const double xo = msToX(it.startMs + it.durationMs - it.overlapMs);
            QRectF orr(xo, br.top(), br.right() - xo, br.height());
            p.fillRect(orr.intersected(br), QColor(kOverlap.red(), kOverlap.green(), kOverlap.blue(), 200));
        }
        if (it.pastEndMs > 0) {
            const double xo = msToX(it.startMs + it.durationMs - it.pastEndMs);
            QRectF orr(xo, br.top(), br.right() - xo, br.height());
            p.fillRect(orr.intersected(br), QColor(kPastEnd.red(), kPastEnd.green(), kPastEnd.blue(), 200));
        }

        const bool sel = (it.id == m_selectedId);
        QPen pen(sel ? pal.color(QPalette::HighlightedText) : kAccent.darker(140), sel ? 2.0 : 1.0);
        if (it.estimated)
            pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(br.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);

        // Actual waveform from the cached audio clip. For ungenerated clips, show text only.
        const auto found = m_peaks.constFind(it.audioPath);
        if (found != m_peaks.cend() && !found->isEmpty() && br.width() > 12) {
            p.save(); p.setClipPath(path);
            QColor wave = accentText; wave.setAlpha(220);
            p.setPen(QPen(wave, 1.5, Qt::SolidLine, Qt::RoundCap));
            const QRectF visible = br.intersected(QRectF(r));
            const int x0 = std::max(0, int(visible.left())+2), x1 = std::min(width(), int(visible.right())-2);
            for (int x = x0; x < x1; x += 3) {
                const double f0 = std::clamp((x-br.left())/br.width(),0.,1.);
                const double f1 = std::clamp((x+3-br.left())/br.width(),0.,1.);
                const int count = int(found->size());
                const int first = std::min(count-1, int(f0*count));
                const int last = std::min(count-1, int(f1*count));
                float peak = 0;
                for (int j = first; j <= last; ++j) peak = std::max(peak, found->at(j));
                const double amplitude = peak * (br.height()-6)/2;
                p.drawLine(QPointF(x, br.center().y()-amplitude), QPointF(x, br.center().y()+amplitude));
            }
            p.restore();
        }
        // Marca de inicio
        p.setPen(QPen(accentText, 1.5));
        p.drawLine(QPointF(br.left(), br.top()), QPointF(br.left(), br.bottom()));
        if (br.width() > 18) {
            p.setPen(accentText);
            const QRectF tr = br.adjusted(4, 2, -3, -2);
            const QString label = (found == m_peaks.cend() || found->isEmpty())
                ? QStringLiteral("%1  %2").arg(i + 1).arg(it.text) : QString::number(i + 1);
            if (found != m_peaks.cend() && !found->isEmpty()) {
                p.fillRect(QRectF(br.left()+3, br.top()+2, p.fontMetrics().horizontalAdvance(label)+5, p.fontMetrics().height()), fill.darker(140));
            }
            p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(label, Qt::ElideRight, static_cast<int>(tr.width())));
        }
    }

    // Cabezal de reproducción
    const double px = msToX(m_positionMs);
    if (px >= -2 && px <= r.width() + 2) {
        p.setPen(QPen(kPlayhead, 2));
        p.drawLine(QPointF(px, 0), QPointF(px, r.height()));
        QPainterPath tri;
        tri.moveTo(px - 5, 0);
        tri.lineTo(px + 5, 0);
        tri.lineTo(px, 7);
        tri.closeSubpath();
        p.fillPath(tri, kPlayhead);
    }

    if (m_items.isEmpty()) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(r.adjusted(0, kRulerH + kVideoTrackH, 0, 0), Qt::AlignCenter,
                   tr("Marcá un punto con F5 y escribí la narración"));
    }
}

void TimelineWidget::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_pressPos = e->pos();
    m_dragMoved = false;
    const int idx = (e->pos().y() > kRulerH) ? itemAt(e->pos()) : -1;
    if (idx >= 0) {
        m_drag = Drag::Item;
        m_dragIndex = idx;
        m_dragStartMs = m_items.at(idx).startMs;
        m_dragGrabOffsetMs = xToMs(e->position().x()) - m_items.at(idx).startMs;
    } else {
        m_drag = Drag::Scrub;
        emit seekRequested(std::max<qint64>(0, xToMs(e->position().x())));
    }
}

void TimelineWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag == Drag::Scrub) {
        emit seekRequested(std::max<qint64>(0, xToMs(e->position().x())));
        return;
    }
    if (m_drag == Drag::Item) {
        if (!m_dragMoved && (e->pos() - m_pressPos).manhattanLength() < 4)
            return;
        m_dragMoved = true;
        qint64 ms = xToMs(e->position().x()) - m_dragGrabOffsetMs;
        if (!(e->modifiers() & Qt::ShiftModifier))
            ms = ((ms + kSnapMs / 2) / kSnapMs) * kSnapMs;
        m_dragStartMs = std::clamp<qint64>(ms, 0, m_durationMs > 0 ? m_durationMs - 1 : std::max<qint64>(0, ms));
        setCursor(Qt::ClosedHandCursor);
        QToolTip::showText(e->globalPosition().toPoint(), MediaTools::formatClock(m_dragStartMs), this);
        update();
        return;
    }
    setCursor(e->pos().y() > kRulerH && itemAt(e->pos()) >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    if (m_drag == Drag::Item && m_dragIndex >= 0 && m_dragIndex < m_items.size()) {
        const TimelineItem it = m_items.at(m_dragIndex);
        if (m_dragMoved && m_dragStartMs != it.startMs)
            emit itemMoved(it.id, m_dragStartMs);
        else
            emit itemClicked(it.id);
    }
    m_drag = Drag::None;
    m_dragIndex = -1;
    m_dragMoved = false;
    unsetCursor();
    QToolTip::hideText();
    update();
}

void TimelineWidget::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->pos().y() <= kRulerH)
        zoomToFit();
}

void TimelineWidget::wheelEvent(QWheelEvent *e)
{
    const double delta = e->angleDelta().y() != 0 ? e->angleDelta().y() : e->angleDelta().x();
    if (delta == 0)
        return;
    const double curMpp = m_msPerPx > 0.0 ? m_msPerPx : static_cast<double>(totalMs()) / std::max(1, width());
    if (e->modifiers() & Qt::ControlModifier) {
        const double anchorX = e->position().x();
        const double anchorMs = m_viewStartMs + anchorX * curMpp;
        double mpp = curMpp * std::pow(0.85, delta / 120.0);
        mpp = std::max(mpp, 2.0); // máximo zoom: 2 ms por píxel
        m_msPerPx = mpp;
        m_viewStartMs = anchorMs - anchorX * mpp;
    } else {
        if (m_msPerPx <= 0.0)
            return;
        m_viewStartMs -= (delta / 120.0) * width() * curMpp * 0.15;
    }
    clampView();
    update();
    e->accept();
}

void TimelineWidget::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    clampView();
}

bool TimelineWidget::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip && m_drag == Drag::None) {
        auto *he = static_cast<QHelpEvent *>(e);
        const int idx = he->pos().y() > kRulerH ? itemAt(he->pos()) : -1;
        if (idx >= 0) {
            const TimelineItem &it = m_items.at(idx);
            QString tip = QStringLiteral("<b>#%1 · %2</b> (%3%4)<br>%5")
                              .arg(idx + 1)
                              .arg(MediaTools::formatClock(it.startMs), it.estimated ? QStringLiteral("≈") : QString(),
                                   MediaTools::formatSeconds(it.durationMs), it.text.toHtmlEscaped());
            if (it.overlapMs > 0)
                tip += tr("<br><span style='color:#d94a4a'>Pisa al siguiente por %1</span>")
                           .arg(MediaTools::formatSeconds(it.overlapMs));
            if (it.pastEndMs > 0)
                tip += tr("<br><span style='color:#e08a1e'>Se pasa del final del video por %1</span>")
                           .arg(MediaTools::formatSeconds(it.pastEndMs));
            QToolTip::showText(he->globalPos(), tip, this);
        } else {
            QToolTip::showText(he->globalPos(), MediaTools::formatClock(xToMs(he->pos().x())), this);
        }
        return true;
    }
    return QWidget::event(e);
}
