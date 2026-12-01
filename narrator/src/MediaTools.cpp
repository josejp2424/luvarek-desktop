// SPDX-License-Identifier: GPL-3.0-or-later
#include "MediaTools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace MediaTools {

ProbeInfo probe(const QString &path, int timeoutMs)
{
    ProbeInfo info;
    QProcess p;
    p.start(QStringLiteral("ffprobe"),
            {QStringLiteral("-v"), QStringLiteral("error"),
             QStringLiteral("-show_entries"),
             QStringLiteral("format=duration:stream=codec_type,codec_name"),
             QStringLiteral("-of"), QStringLiteral("json"), path});
    if (!p.waitForStarted(3000)) {
        info.error = QObject::tr("No se encontró ffprobe (instalá el paquete ffmpeg).");
        return info;
    }
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        info.error = QObject::tr("ffprobe tardó demasiado en analizar el archivo.");
        return info;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        info.error = QString::fromUtf8(p.readAllStandardError()).trimmed();
        if (info.error.isEmpty())
            info.error = QObject::tr("ffprobe no pudo leer el archivo.");
        return info;
    }

    const QJsonObject root = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    const double secs = root.value(QStringLiteral("format")).toObject()
                            .value(QStringLiteral("duration")).toString().toDouble();
    info.durationMs = static_cast<qint64>(secs * 1000.0 + 0.5);
    for (const QJsonValue &v : root.value(QStringLiteral("streams")).toArray()) {
        const QJsonObject s = v.toObject();
        const QString type = s.value(QStringLiteral("codec_type")).toString();
        if (type == QLatin1String("video") && !info.hasVideo) {
            // Las carátulas (mjpeg/png embebidos) también aparecen como "video"
            const QString codec = s.value(QStringLiteral("codec_name")).toString();
            if (codec == QLatin1String("mjpeg") || codec == QLatin1String("png"))
                continue;
            info.hasVideo = true;
            info.videoCodec = codec;
        } else if (type == QLatin1String("audio")) {
            info.hasAudio = true;
        }
    }
    info.ok = true;
    return info;
}

qint64 audioDurationMs(const QString &path)
{
    const ProbeInfo info = probe(path, 6000);
    if (!info.ok || info.durationMs <= 0)
        return -1;
    return info.durationMs;
}

QString findExecutable(const QStringList &names)
{
    for (const QString &n : names) {
        const QString found = QStandardPaths::findExecutable(n);
        if (!found.isEmpty())
            return found;
    }
    return {};
}

QString formatClock(qint64 ms)
{
    if (ms < 0)
        ms = 0;
    const qint64 totalSec = ms / 1000;
    const int tenths = static_cast<int>((ms % 1000) / 100);
    const int sec = static_cast<int>(totalSec % 60);
    const qint64 totalMin = totalSec / 60;
    if (totalMin >= 60) {
        return QStringLiteral("%1:%2:%3.%4")
            .arg(totalMin / 60)
            .arg(totalMin % 60, 2, 10, QLatin1Char('0'))
            .arg(sec, 2, 10, QLatin1Char('0'))
            .arg(tenths);
    }
    return QStringLiteral("%1:%2.%3")
        .arg(totalMin, 2, 10, QLatin1Char('0'))
        .arg(sec, 2, 10, QLatin1Char('0'))
        .arg(tenths);
}

QString formatSrt(qint64 ms)
{
    if (ms < 0)
        ms = 0;
    return QStringLiteral("%1:%2:%3,%4")
        .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
        .arg((ms % 3600000) / 60000, 2, 10, QLatin1Char('0'))
        .arg((ms % 60000) / 1000, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

QString formatSeconds(qint64 ms)
{
    return QStringLiteral("%1 s").arg(ms / 1000.0, 0, 'f', 1);
}

bool parseClock(const QString &text, qint64 &ms)
{
    static const QRegularExpression re(
        QStringLiteral("^\\s*(?:(?:(\\d+):)?(\\d+):)?(\\d+)(?:[.,](\\d{1,3}))?\\s*$"));
    const QRegularExpressionMatch m = re.match(text);
    if (!m.hasMatch())
        return false;
    const qint64 h = m.captured(1).toLongLong();
    const qint64 mi = m.captured(2).toLongLong();
    const qint64 s = m.captured(3).toLongLong();
    QString frac = m.captured(4);
    while (frac.size() < 3)
        frac += QLatin1Char('0');
    ms = ((h * 60 + mi) * 60 + s) * 1000 + frac.toLongLong();
    return true;
}

bool videoCodecFitsMp4(const QString &codec)
{
    static const QStringList ok = {
        QStringLiteral("h264"), QStringLiteral("hevc"), QStringLiteral("av1"),
        QStringLiteral("mpeg4"), QStringLiteral("vp9"), QStringLiteral("mpeg2video")};
    return ok.contains(codec);
}

} // namespace MediaTools
