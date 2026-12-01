// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — mezcla final con FFmpeg (asíncrona, cancelable, con progreso)
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

struct ExportOptions {
    enum AudioMode { Replace = 0, Mix = 1, Duck = 2 };

    QString outputPath;
    bool audioOnly = false;
    AudioMode audioMode = Duck;
    int originalVolumePct = 100;   // volumen del audio original (Mix / Duck)
    int narrationVolumePct = 100;
    // Subtítulos a incrustar: 0 ninguno, 1 idioma del guion, 2 idioma de la voz/traducción, 3 ambos
    int subtitleMode = 0;
    QString audioLangIso3;   // idioma de la narración para etiquetar la pista de audio (eng, spa…)
};

struct SubtitleTrack {
    QString path;      // .srt
    QString iso3;      // spa, eng…
    QString title;     // "Español"
    bool isDefault = false;
};

struct PlacedClip {
    qint64 startMs = 0;
    QString path;
    double tempo = 1.0;
};

class Renderer : public QObject {
    Q_OBJECT

public:
    explicit Renderer(QObject *parent = nullptr);
    ~Renderer() override;

    // videoPath vacío sólo si audioOnly. totalMs = duración del video
    // (o del final de la narración si no hay video). subs: pistas de subtítulos (opcional).
    bool start(const QString &videoPath, bool videoHasAudio, qint64 totalMs,
               const QList<PlacedClip> &clips, const ExportOptions &opt,
               const QList<SubtitleTrack> &subs, QString &err);
    void cancel();
    bool isRunning() const { return m_proc != nullptr; }

    // Arma los argumentos de ffmpeg (expuesto para pruebas / depuración).
    static QStringList buildArgs(const QString &videoPath, bool videoHasAudio, qint64 totalMs,
                                 const QList<PlacedClip> &clips, const ExportOptions &opt,
                                 const QList<SubtitleTrack> &subs, const QString &outPath);

signals:
    void progress(int percent, const QString &detail);
    void finished(bool ok, const QString &message);

private:
    void onStdout();
    void onFinished(int code, int status);

    QProcess *m_proc = nullptr;
    QString m_partialPath;
    QString m_finalPath;
    qint64 m_totalMs = 0;
    QByteArray m_stdoutBuf;
    QByteArray m_stderrTail;
    bool m_canceled = false;
};
