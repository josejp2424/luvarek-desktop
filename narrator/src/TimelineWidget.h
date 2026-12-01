// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — línea de tiempo con bloques de narración (arrastrables)
#pragma once

#include <QList>
#include <QString>
#include <QWidget>
#include <QHash>
#include <QQueue>
#include <QProcess>
#include <QTimer>
#include <QVector>

struct TimelineItem {
    int id = 0;
    qint64 startMs = 0;
    qint64 durationMs = 0;
    bool estimated = true;
    qint64 overlapMs = 0;
    qint64 pastEndMs = 0;
    QString text;
    QString audioPath;
};

class TimelineWidget : public QWidget {
    Q_OBJECT

public:
    explicit TimelineWidget(QWidget *parent = nullptr);

    void setDuration(qint64 ms);
    void setItems(const QList<TimelineItem> &items);
    void setPosition(qint64 ms, bool follow);
    void setSelectedId(int id);
    void zoomToFit();
    void zoomBy(double factor);
    void clearWaveforms();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void seekRequested(qint64 ms);
    void itemClicked(int id);
    void itemMoved(int id, qint64 newStartMs);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool event(QEvent *e) override;

private:
    qint64 xToMs(double x) const;
    double msToX(qint64 ms) const;
    int itemAt(const QPoint &p) const; // índice en m_items, o -1
    QRectF itemRect(const TimelineItem &it) const;
    qint64 totalMs() const;
    void clampView();

    void nextWaveform();
    void finishWaveform(bool ok);
    QHash<QString, QVector<float>> m_peaks;
    QQueue<QString> m_waveQueue;
    QProcess *m_waveProcess = nullptr;
    QTimer *m_waveTimeout = nullptr;
    QString m_waveFile;
    QByteArray m_waveData;
    QList<TimelineItem> m_items;
    qint64 m_durationMs = 0;
    qint64 m_positionMs = 0;
    int m_selectedId = -1;

    double m_msPerPx = 0.0;  // 0 = ajustar al ancho
    double m_viewStartMs = 0.0;

    enum class Drag { None, Scrub, Item } m_drag = Drag::None;
    int m_dragIndex = -1;
    qint64 m_dragGrabOffsetMs = 0;
    qint64 m_dragStartMs = 0;
    QPoint m_pressPos;
    bool m_dragMoved = false;
};
