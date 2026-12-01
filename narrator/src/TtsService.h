// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — síntesis de voz asíncrona con caché en disco
#pragma once

#include "Project.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QStringList>
#include <memory>

class QProcess;
class QTimer;
class QTemporaryDir;

class TtsService : public QObject {
    Q_OBJECT

public:
    explicit TtsService(QObject *parent = nullptr);
    ~TtsService() override;

    // --- Utilidades estáticas -------------------------------------------------
    static QString cacheDir();
    static qint64 cacheSizeBytes();
    static void clearCache();

    static QString normalizeText(const QString &text);
    static QString cacheKey(const TtsSettings &s, const QString &text);
    static QString clipPath(const TtsSettings &s, const QString &text);
    // Duración guardada en caché, o -1 si el clip no existe todavía.
    static qint64 cachedDurationMs(const TtsSettings &s, const QString &text);

    // ¿Está instalado el motor? Si no, devuelve en hint cómo instalarlo.
    static bool engineAvailable(const QString &engine, QString *hint = nullptr);

    // Voces sugeridas para un idioma (código es, en, pt…)
    static QStringList defaultEdgeVoices(const QString &lang);
    static QStringList espeakVoices(const QString &lang);
    // Voz por defecto razonable para motor + idioma
    static QString defaultVoice(const QString &engine, const QString &lang);
    // ¿La voz pertenece a ese idioma? (para filtrar la lista completa de Edge)
    static bool edgeVoiceMatches(const QString &voice, const QString &lang);
    // Lista (nombre visible, ruta .onnx) de modelos Piper; primero los del idioma pedido.
    static QList<QPair<QString, QString>> scanPiperModels(const QStringList &extraDirs, const QString &lang);
    static QStringList defaultPiperDirs();

    // --- Cola de síntesis -----------------------------------------------------
    // Encola la síntesis; si ya está en caché o en cola no hace nada.
    // Devuelve la clave del clip.
    QString enqueue(const TtsSettings &s, const QString &text);
    void cancelAll();
    bool isBusy() const;
    bool isQueued(const QString &key) const;

    // Descarga la lista de voces de edge-tts de forma asíncrona.
    void fetchEdgeVoices();

signals:
    void clipReady(const QString &key, qint64 durationMs);
    void clipFailed(const QString &key, const QString &error);
    void queueProgress(int done, int total);
    void chunkProgress(int current, int total, int attempt);
    void queueFinished(int failures, const QString &lastError);
    void edgeVoicesFetched(const QStringList &voices, const QString &error);

private:
    struct Job {
        QString key;
        TtsSettings settings;
        QString text;
        QStringList chunks;
        qsizetype chunkIndex = 0;
        int attempt = 1;
        bool joining = false;
        std::shared_ptr<QTemporaryDir> workspace;
    };
    struct Running {
        Job job;
        QString tmpOut;
        QString textFile;
        QTimer *timeout = nullptr;
        bool timedOut = false;
        bool retryable = true;
        int timeoutMs = 120000;
    };

    void pump();
    void startJob(Job job);
    void finishJob(QProcess *proc, bool ok, const QString &error);
    int maxParallel() const;

    QList<Job> m_queue;
    QHash<QProcess *, Running> m_running;
    int m_done = 0;
    int m_total = 0;
    int m_failures = 0;
    QString m_lastError;
    QProcess *m_voiceListProc = nullptr;
};
