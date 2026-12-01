// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — modelo del guion (multi-idioma), cálculo de tiempos y E/S (JSON / SRT)
#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QtGlobal>

// --------------------------------------------------------------------------
// Idiomas del ecosistema Essora
// --------------------------------------------------------------------------
namespace Lang {

struct Info {
    QString code;     // es, en, pt…
    QString name;     // nombre en español: "Inglés"
    QString iso3;     // ISO 639-2/B para pistas de subtítulos (spa, eng…)
    QString deepl;    // código de destino en DeepL (EN-US, PT-BR…)
};

const QList<Info> &all();
Info info(const QString &code);
QString name(const QString &code);
QString iso3(const QString &code);

} // namespace Lang

// --------------------------------------------------------------------------

struct Segment {
    int id = 0;                       // identificador estable en memoria (no se guarda)
    qint64 startMs = 0;
    QString text;                     // texto original (idioma del guion)
    QMap<QString, QString> tr;        // traducciones por código de idioma

    // Texto en el idioma pedido: el original si lang == srcLang.
    QString textIn(const QString &lang, const QString &srcLang) const
    {
        return lang == srcLang ? text : tr.value(lang);
    }
};

struct TtsSettings {
    QString engine = QStringLiteral("edge"); // "edge" | "piper" | "espeak"
    QString voice;                           // nombre de voz, o ruta al .onnx en piper
    double rate = 1.0;                       // 0.70 … 1.50
};

struct ProjectData {
    QString videoPath;
    bool hasSettings = false;
    QString srcLang = QStringLiteral("es");    // idioma en el que se escribe el guion
    QString narrLang = QStringLiteral("es");   // idioma de la voz
    QString targetLang = QStringLiteral("en"); // idioma de la columna de traducción
    QMap<QString, TtsSettings> voices;         // voz elegida para cada idioma
    QList<Segment> segments;
};

// Resultado del cálculo de tiempos de cada segmento según la duración real de su voz.
struct SegmentTiming {
    bool missingText = false; // no hay texto en el idioma de la voz (falta traducción)
    qint64 clipMs = -1;       // duración real de la voz (-1 = no generada todavía)
    qint64 estimatedMs = 0;   // estimación por cantidad de caracteres
    bool estimated = true;    // true si se usa la estimación
    double tempo = 1.0;       // aceleración aplicada al exportar (auto-ajuste)
    qint64 effectiveMs = 0;   // duración final que ocupa en el video
    qint64 endMs = 0;
    qint64 overlapMs = 0;     // cuánto pisa al segmento siguiente
    qint64 pastEndMs = 0;     // cuánto se pasa del final del video
};

namespace ProjectIO {

constexpr qint64 kGapMs = 120; // silencio mínimo deseado entre frases

void sortSegments(QList<Segment> &segs);

// Estimación de duración hablada (≈14.5 caracteres/s; ≈6/s en chino/japonés)
qint64 estimateSpeechMs(const QString &text, double rate);

// texts[i] = texto que se narra en el segmento i (vacío = falta).
// clipMs[i] = duración real o -1. videoMs <= 0 si no hay video cargado.
QList<SegmentTiming> computeTimings(const QList<Segment> &segs, const QStringList &texts,
                                    const QList<qint64> &clipMs, double rate, qint64 videoMs,
                                    bool autoFit, double maxTempo);

bool loadJson(const QString &path, ProjectData &out, QString &err);
bool saveJson(const QString &path, const ProjectData &data, QString &err);

bool loadSrt(const QString &path, QList<Segment> &out, QString &err);
// Guarda los subtítulos en el idioma pedido; omite segmentos sin texto en ese idioma.
bool saveSrt(const QString &path, const QList<Segment> &segs, const QList<qint64> &endsMs,
             const QString &lang, const QString &srcLang, QString &err);

// Fines de subtítulo legibles: usa la duración efectiva de la voz, sin pisar al siguiente.
QList<qint64> subtitleEnds(const QList<Segment> &segs, const QList<SegmentTiming> &timings, qint64 videoMs = 0);

} // namespace ProjectIO
