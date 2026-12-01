// SPDX-License-Identifier: GPL-3.0-or-later
#include "Renderer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <cstdio>

namespace {

QString secs(qint64 ms)
{
    return QString::number(ms / 1000.0, 'f', 3);
}

QString lowerExt(const QString &path)
{
    return QFileInfo(path).suffix().toLower();
}

const QString kFmt = QStringLiteral("aresample=48000,aformat=sample_fmts=fltp:channel_layouts=stereo");

} // namespace

Renderer::Renderer(QObject *parent)
    : QObject(parent)
{
}

Renderer::~Renderer()
{
    cancel();
}

QStringList Renderer::buildArgs(const QString &videoPath, bool videoHasAudio, qint64 totalMs,
                                const QList<PlacedClip> &clips, const ExportOptions &opt,
                                const QList<SubtitleTrack> &subs, const QString &outPath)
{
    const bool audioOnly = opt.audioOnly || videoPath.isEmpty();
    const QString ext = lowerExt(outPath);
    QStringList a{QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-y")};

    if (!audioOnly)
        a << QStringLiteral("-i") << videoPath;
    for (const PlacedClip &c : clips)
        a << QStringLiteral("-i") << c.path;
    const bool withSubs = !audioOnly && !subs.isEmpty();
    const int subsInput = (audioOnly ? 0 : 1) + static_cast<int>(clips.size());
    if (withSubs)
        for (const SubtitleTrack &s : subs)
            a << QStringLiteral("-i") << s.path;

    // --- Grafo de filtros ----------------------------------------------------
    const int base = audioOnly ? 0 : 1;
    const QString T = secs(totalMs);
    QStringList g;
    QString mixInputs;
    for (int k = 0; k < clips.size(); ++k) {
        const PlacedClip &c = clips.at(k);
        QString chain = QStringLiteral("[%1:a]%2").arg(base + k).arg(kFmt);
        if (c.tempo > 1.001)
            chain += QStringLiteral(",atempo=%1").arg(c.tempo, 0, 'f', 4);
        if (c.startMs > 0)
            chain += QStringLiteral(",adelay=%1|%1").arg(c.startMs);
        chain += QStringLiteral("[n%1]").arg(k);
        g << chain;
        mixInputs += QStringLiteral("[n%1]").arg(k);
    }
    const QString narrVol = QStringLiteral("volume=%1").arg(opt.narrationVolumePct / 100.0, 0, 'f', 2);
    if (clips.size() == 1)
        g << QStringLiteral("[n0]%1,apad,atrim=end=%2[narr]").arg(narrVol, T);
    else
        g << QStringLiteral("%1amix=inputs=%2:normalize=0:dropout_transition=0,%3,apad,atrim=end=%4[narr]")
                 .arg(mixInputs)
                 .arg(clips.size())
                 .arg(narrVol, T);

    const bool useOriginal = !audioOnly && videoHasAudio && opt.audioMode != ExportOptions::Replace;
    if (!useOriginal) {
        g << QStringLiteral("[narr]anull[aout]");
    } else {
        const QString origVol = QStringLiteral("volume=%1").arg(opt.originalVolumePct / 100.0, 0, 'f', 2);
        g << QStringLiteral("[0:a:0]%1,%2,apad,atrim=end=%3[orig]").arg(kFmt, origVol, T);
        if (opt.audioMode == ExportOptions::Mix) {
            g << QStringLiteral("[orig][narr]amix=inputs=2:normalize=0:duration=first[aout]");
        } else { // Duck: baja el original automáticamente mientras habla la voz
            g << QStringLiteral("[narr]asplit=2[nsc][nmix]");
            g << QStringLiteral("[orig][nsc]sidechaincompress=threshold=0.02:ratio=12:attack=15:release=400:"
                                "level_sc=1.5[duck]");
            g << QStringLiteral("[duck][nmix]amix=inputs=2:normalize=0:duration=first[aout]");
        }
    }
    a << QStringLiteral("-filter_complex") << g.join(QLatin1Char(';'));

    // --- Mapeo y códecs -------------------------------------------------------
    if (!audioOnly)
        a << QStringLiteral("-map") << QStringLiteral("0:v:0");
    a << QStringLiteral("-map") << QStringLiteral("[aout]");
    if (withSubs)
        for (int i = 0; i < subs.size(); ++i)
            a << QStringLiteral("-map") << QStringLiteral("%1:0").arg(subsInput + i);

    if (!audioOnly)
        a << QStringLiteral("-map_metadata") << QStringLiteral("0") << QStringLiteral("-c:v")
          << QStringLiteral("copy");

    // Pista de audio: predeterminada y con el idioma de la voz
    a << QStringLiteral("-disposition:a:0") << QStringLiteral("default");
    if (!opt.audioLangIso3.isEmpty())
        a << QStringLiteral("-metadata:s:a:0") << QStringLiteral("language=%1").arg(opt.audioLangIso3);

    if (ext == QLatin1String("wav"))
        a << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le");
    else if (ext == QLatin1String("flac"))
        a << QStringLiteral("-c:a") << QStringLiteral("flac");
    else if (ext == QLatin1String("mp3"))
        a << QStringLiteral("-c:a") << QStringLiteral("libmp3lame") << QStringLiteral("-q:a") << QStringLiteral("2");
    else if (ext == QLatin1String("webm") || ext == QLatin1String("opus") || ext == QLatin1String("ogg"))
        a << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a") << QStringLiteral("160k");
    else
        a << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("192k");

    if (withSubs) {
        QString sc = QStringLiteral("srt");
        if (ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("mov"))
            sc = QStringLiteral("mov_text");
        else if (ext == QLatin1String("webm"))
            sc = QStringLiteral("webvtt");
        a << QStringLiteral("-c:s") << sc;
        for (int i = 0; i < subs.size(); ++i) {
            const SubtitleTrack &s = subs.at(i);
            a << QStringLiteral("-metadata:s:s:%1").arg(i) << QStringLiteral("language=%1").arg(s.iso3);
            a << QStringLiteral("-metadata:s:s:%1").arg(i) << QStringLiteral("title=%1").arg(s.title);
            a << QStringLiteral("-disposition:s:%1").arg(i) << (s.isDefault ? QStringLiteral("default") : QStringLiteral("0"));
        }
    }
    if (ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("mov")
        || ext == QLatin1String("m4a"))
        a << QStringLiteral("-movflags") << QStringLiteral("+faststart");

    // Duración exacta: ni subtítulos ni narración pueden alargar el archivo final
    if (totalMs > 0)
        a << QStringLiteral("-t") << T;
    a << QStringLiteral("-progress") << QStringLiteral("pipe:1") << QStringLiteral("-nostats");
    a << outPath;
    return a;
}

bool Renderer::start(const QString &videoPath, bool videoHasAudio, qint64 totalMs,
                     const QList<PlacedClip> &clips, const ExportOptions &opt,
                     const QList<SubtitleTrack> &subs, QString &err)
{
    if (m_proc) {
        err = tr("Ya hay una exportación en curso.");
        return false;
    }
    if (clips.isEmpty()) {
        err = tr("No hay clips de voz para mezclar.");
        return false;
    }
    if (!opt.audioOnly && !videoPath.isEmpty()) {
        const QString a = QFileInfo(videoPath).canonicalFilePath();
        const QString b = QFileInfo(opt.outputPath).canonicalFilePath();
        if (!b.isEmpty() && a == b) {
            err = tr("El archivo de salida no puede ser el mismo video de origen.");
            return false;
        }
    }

    const QFileInfo outInfo(opt.outputPath);
    m_finalPath = outInfo.absoluteFilePath();
    m_partialPath = outInfo.absolutePath() + QStringLiteral("/.") + outInfo.completeBaseName()
                    + QStringLiteral(".parcial.") + outInfo.suffix();
    m_totalMs = std::max<qint64>(1, totalMs);
    m_stdoutBuf.clear();
    m_stderrTail.clear();
    m_canceled = false;

    const QStringList args = buildArgs(videoPath, videoHasAudio, totalMs, clips, opt, subs, m_partialPath);

    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &Renderer::onStdout);
    connect(m_proc, &QProcess::readyReadStandardError, this, [this]() {
        m_stderrTail += m_proc->readAllStandardError();
        if (m_stderrTail.size() > 16384)
            m_stderrTail = m_stderrTail.right(16384);
    });
    connect(m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus st) { onFinished(code, static_cast<int>(st)); });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_proc)
            return;
        m_proc->deleteLater();
        m_proc = nullptr;
        emit finished(false, tr("No se pudo ejecutar ffmpeg. Instalalo con: sudo apt install ffmpeg"));
    });
    emit progress(0, tr("Mezclando audio con FFmpeg (el video no se recomprime)…"));
    m_proc->start(QStringLiteral("ffmpeg"), args);
    return true;
}

void Renderer::cancel()
{
    if (!m_proc)
        return;
    m_canceled = true;
    m_proc->kill();
    m_proc->waitForFinished(3000);
}

void Renderer::onStdout()
{
    m_stdoutBuf += m_proc->readAllStandardOutput();
    int nl;
    while ((nl = m_stdoutBuf.indexOf('\n')) >= 0) {
        const QByteArray line = m_stdoutBuf.left(nl).trimmed();
        m_stdoutBuf.remove(0, nl + 1);
        qint64 us = -1;
        if (line.startsWith("out_time_us="))
            us = line.mid(12).toLongLong();
        else if (line.startsWith("out_time_ms=")) // en ffmpeg también son microsegundos
            us = line.mid(12).toLongLong();
        if (us >= 0) {
            const int pct = static_cast<int>(std::clamp<qint64>(us / 10 / m_totalMs, 0, 100));
            emit progress(pct, tr("Mezclando audio… %1%").arg(pct));
        }
    }
}

void Renderer::onFinished(int code, int status)
{
    QProcess *p = m_proc;
    m_proc = nullptr;
    if (p)
        p->deleteLater();

    if (m_canceled) {
        QFile::remove(m_partialPath);
        emit finished(false, tr("Exportación cancelada."));
        return;
    }
    if (status != QProcess::NormalExit || code != 0) {
        QFile::remove(m_partialPath);
        QStringList lines = QString::fromUtf8(m_stderrTail).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (lines.size() > 12)
            lines = lines.mid(lines.size() - 12);
        emit finished(false, tr("FFmpeg falló (código %1):\n\n%2").arg(code).arg(lines.join(QLatin1Char('\n'))));
        return;
    }
    if (std::rename(QFile::encodeName(m_partialPath).constData(), QFile::encodeName(m_finalPath).constData()) != 0) {
        emit finished(false, tr("No se pudo renombrar %1 a %2").arg(m_partialPath, m_finalPath));
        return;
    }
    emit progress(100, tr("Listo"));
    emit finished(true, m_finalPath);
}
