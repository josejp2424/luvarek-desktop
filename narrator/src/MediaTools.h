// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — utilidades de medios (ffprobe, formatos de tiempo, ejecutables)
#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace MediaTools {

struct ProbeInfo {
    bool ok = false;
    qint64 durationMs = 0;
    bool hasVideo = false;
    bool hasAudio = false;
    QString videoCodec;
    QString error;
};

// Analiza un archivo con ffprobe (bloqueante, con timeout).
ProbeInfo probe(const QString &path, int timeoutMs = 10000);

// Duración de un archivo de audio en ms, o -1 si falla.
qint64 audioDurationMs(const QString &path);

// Devuelve la ruta del primer ejecutable encontrado de la lista, o vacío.
QString findExecutable(const QStringList &names);

// Formatos de tiempo
QString formatClock(qint64 ms);    // mm:ss.d  (h:mm:ss.d si dura 1 h o más)
QString formatSrt(qint64 ms);      // hh:mm:ss,mmm
QString formatSeconds(qint64 ms);  // 3.4 s

// Acepta "ss", "ss.d", "mm:ss", "mm:ss.mmm", "h:mm:ss.d" (también con coma decimal).
bool parseClock(const QString &text, qint64 &ms);

// ¿El códec de video se puede copiar dentro de un .mp4 sin problemas?
bool videoCodecFitsMp4(const QString &codec);

} // namespace MediaTools
