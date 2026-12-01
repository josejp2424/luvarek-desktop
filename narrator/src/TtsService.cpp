// SPDX-License-Identifier: GPL-3.0-or-later
#include "TtsService.h"
#include "MediaTools.h"
#include "i18n.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QTemporaryDir>
#include <algorithm>

namespace {

constexpr int kMinTimeoutMs = 120000;
constexpr int kEdgeChunkBytes = 1400;
constexpr int kEdgeAttempts = 3;

// Prefer sentence ends, then word boundaries; never split a UTF-16 surrogate pair.
// The limit is measured in UTF-8 bytes so CJK and Arabic are handled as well.
QStringList edgeChunks(const QString &text)
{
    QStringList result;
    qsizetype start = 0;
    while (start < text.size()) {
        qsizetype end = start, wordEnd = start, sentenceEnd = start;
        int bytes = 0;
        while (end < text.size()) {
            const QChar c = text.at(end);
            const qsizetype n = c.isHighSurrogate() && end + 1 < text.size()
                && text.at(end + 1).isLowSurrogate() ? 2 : 1;
            const int cost = n == 2 ? 4 : c.unicode() < 0x80 ? 1 : c.unicode() < 0x800 ? 2 : 3;
            if (bytes + cost > kEdgeChunkBytes)
                break;
            bytes += cost;
            end += n;
            if (c.isSpace()) {
                wordEnd = end;
                if (end >= start + 2 && QStringLiteral(".!?。！？؟।…").contains(text.at(end - 2)))
                    sentenceEnd = end;
            } else if (QStringLiteral("。！？؟।").contains(c)) {
                sentenceEnd = end;
            }
        }
        if (end < text.size()) {
            if (sentenceEnd > start + (end - start) / 2)
                end = sentenceEnd;
            else if (wordEnd > start)
                end = wordEnd;
        }
        const QString part = text.mid(start, end - start).trimmed();
        if (!part.isEmpty())
            result.append(part);
        start = end;
    }
    return result;
}

QString edgePartName(qsizetype index)
{
    return QStringLiteral("part-%1.mp3").arg(index);
}

int synthesisTimeout(const QString &text, double rate)
{
    // Time to synthesize varies by voice, connection and engine. Allow twice
    // the estimated playback duration plus a minute, with sensible bounds.
    const qint64 estimate = ProjectIO::estimateSpeechMs(text, rate);
    return int(std::clamp<qint64>(60000 + 2 * estimate, kMinTimeoutMs, 1800000));
}
constexpr const char *kCacheFormat = "v2";

// Busca un ejecutable en PATH y además en ~/.local/bin (pipx / pip --user),
// que muchas veces no está en el PATH de las sesiones gráficas.
QString toolPath(const QString &name)
{
    QString p = QStandardPaths::findExecutable(name);
    if (!p.isEmpty())
        return p;
    const QStringList extra = {QDir::homePath() + QStringLiteral("/.local/bin"),
                               QStringLiteral("/usr/bin"), QStringLiteral("/usr/local/bin"), QStringLiteral("/opt/piper"),
                               QStringLiteral("/opt/piper/bin")};
    return QStandardPaths::findExecutable(name, extra);
}

bool pythonHasPiperModule()
{
    static int cached = -1;
    if (cached >= 0)
        return cached == 1;
    QProcess p;
    p.start(QStringLiteral("python3"), {QStringLiteral("-c"), QStringLiteral("import piper")});
    cached = (p.waitForFinished(4000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) ? 1 : 0;
    return cached == 1;
}

QString lastLines(const QByteArray &raw, int count)
{
    QStringList lines = QString::fromUtf8(raw).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (QString &l : lines)
        l = l.trimmed();
    lines.removeAll(QString());
    if (lines.size() > count)
        lines = lines.mid(lines.size() - count);
    QString out = lines.join(QLatin1Char('\n'));
    if (out.size() > 700)
        out = QStringLiteral("…") + out.right(700);
    return out;
}

// Traduce los errores más comunes de los motores a algo entendible.
QString friendlyError(const QString &engine, const QByteArray &stderrRaw)
{
    const QString e = QString::fromUtf8(stderrRaw);
    if (engine == QLatin1String("edge")) {
        if (e.contains(QLatin1String("ClientConnector")) || e.contains(QLatin1String("Cannot connect to host"))
            || e.contains(QLatin1String("getaddrinfo")) || e.contains(QLatin1String("Name or service not known")))
            return QObject::tr("Edge TTS necesita conexión a Internet y no pudo conectarse con el servicio de "
                               "Microsoft. Revisá la red o usá Piper / eSpeak NG para trabajar sin conexión.");
        if (e.contains(QLatin1String("403")) || e.contains(QLatin1String("WSServerHandshakeError")))
            return QObject::tr("Microsoft rechazó la conexión de edge-tts. Actualizalo con:  pipx upgrade edge-tts");
        if (e.contains(QLatin1String("NoAudioReceived")))
            return QObject::tr("Edge TTS no devolvió audio: revisá que el nombre de la voz sea válido "
                               "(botón ↻ para ver la lista).");
    } else if (engine == QLatin1String("piper")) {
        if (e.contains(QLatin1String("No module named")))
            return QObject::tr("Piper no está bien instalado. Instalalo con:  pipx install piper-tts");
    }
    return {};
}

QString clipExtension(const QString &engine)
{
    return engine == QLatin1String("edge") ? QStringLiteral("mp3") : QStringLiteral("wav");
}

QString effectiveVoice(const TtsSettings &s)
{
    if (!s.voice.isEmpty())
        return s.voice;
    if (s.engine == QLatin1String("edge"))
        return QStringLiteral("es-AR-TomasNeural");
    if (s.engine == QLatin1String("espeak"))
        return QStringLiteral("es-419");
    return {};
}

} // namespace

TtsService::TtsService(QObject *parent)
    : QObject(parent)
{
    QDir().mkpath(cacheDir());
}

TtsService::~TtsService()
{
    cancelAll();
    if (m_voiceListProc) {
        m_voiceListProc->disconnect(this);
        m_voiceListProc->kill();
        m_voiceListProc->waitForFinished(500);
    }
}

// ---------------------------------------------------------------- caché ----

QString TtsService::cacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/essora/luvarek-narrator/voces");
}

qint64 TtsService::cacheSizeBytes()
{
    qint64 total = 0;
    QDirIterator it(cacheDir(), QDir::Files);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

void TtsService::clearCache()
{
    QDir dir(cacheDir());
    dir.removeRecursively();
    QDir().mkpath(cacheDir());
}

QString TtsService::normalizeText(const QString &text)
{
    return text.simplified();
}

QString TtsService::cacheKey(const TtsSettings &s, const QString &text)
{
    const QString material = QStringLiteral("%1|%2|%3|%4|%5")
                                 .arg(QLatin1String(kCacheFormat), s.engine, effectiveVoice(s))
                                 .arg(s.rate, 0, 'f', 2)
                                 .arg(normalizeText(text));
    return QString::fromLatin1(
        QCryptographicHash::hash(material.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString TtsService::clipPath(const TtsSettings &s, const QString &text)
{
    return cacheDir() + QLatin1Char('/') + cacheKey(s, text) + QLatin1Char('.') + clipExtension(s.engine);
}

qint64 TtsService::cachedDurationMs(const TtsSettings &s, const QString &text)
{
    const QString clip = clipPath(s, text);
    if (!QFileInfo::exists(clip))
        return -1;
    QFile meta(cacheDir() + QLatin1Char('/') + cacheKey(s, text) + QStringLiteral(".ms"));
    if (meta.open(QIODevice::ReadOnly)) {
        bool ok = false;
        const qint64 v = meta.readAll().trimmed().toLongLong(&ok);
        if (ok && v > 0)
            return v;
    }
    // Clip sin metadato: medirlo y guardar el resultado
    const qint64 d = MediaTools::audioDurationMs(clip);
    if (d > 0 && meta.open(QIODevice::WriteOnly | QIODevice::Truncate))
        meta.write(QByteArray::number(d));
    return d;
}

// ----------------------------------------------------- motores y voces ----

bool TtsService::engineAvailable(const QString &engine, QString *hint)
{
    if (engine == QLatin1String("edge")) {
        if (!toolPath(QStringLiteral("edge-tts")).isEmpty())
            return true;
        if (hint)
            *hint = luvarek::ltr("Edge TTS is not installed. Install the separate edge-tts DEB from Essora, or run: pipx install edge-tts. Internet access is required. Piper and eSpeak NG can be used instead.");
        return false;
    }
    if (engine == QLatin1String("piper")) {
        if (!toolPath(QStringLiteral("piper")).isEmpty() || !toolPath(QStringLiteral("piper-tts")).isEmpty()
            || pythonHasPiperModule())
            return true;
        if (hint)
            *hint = tr("No está instalado Piper. Instalalo con:  pipx install piper-tts  y "
                       "descargá voces .onnx (+ .onnx.json) en ~/.local/share/piper-voices");
        return false;
    }
    if (engine == QLatin1String("espeak")) {
        if (!toolPath(QStringLiteral("espeak-ng")).isEmpty() || !toolPath(QStringLiteral("espeak")).isEmpty())
            return true;
        if (hint)
            *hint = tr("No está instalado eSpeak NG. Instalalo con:  sudo apt install espeak-ng");
        return false;
    }
    if (hint)
        *hint = tr("Motor de voz desconocido.");
    return false;
}

QStringList TtsService::defaultEdgeVoices(const QString &lang)
{
    static const QMap<QString, QStringList> voices = {
        {QStringLiteral("es"),
         {QStringLiteral("es-AR-TomasNeural"), QStringLiteral("es-AR-ElenaNeural"), QStringLiteral("es-UY-MateoNeural"),
          QStringLiteral("es-UY-ValentinaNeural"), QStringLiteral("es-CL-LorenzoNeural"),
          QStringLiteral("es-CL-CatalinaNeural"), QStringLiteral("es-CO-GonzaloNeural"),
          QStringLiteral("es-CO-SalomeNeural"), QStringLiteral("es-MX-JorgeNeural"), QStringLiteral("es-MX-DaliaNeural"),
          QStringLiteral("es-US-AlonsoNeural"), QStringLiteral("es-US-PalomaNeural"),
          QStringLiteral("es-ES-AlvaroNeural"), QStringLiteral("es-ES-ElviraNeural")}},
        {QStringLiteral("en"),
         {QStringLiteral("en-US-AndrewMultilingualNeural"), QStringLiteral("en-US-EmmaMultilingualNeural"),
          QStringLiteral("en-US-BrianMultilingualNeural"), QStringLiteral("en-US-AvaMultilingualNeural"),
          QStringLiteral("en-US-GuyNeural"), QStringLiteral("en-US-AriaNeural"), QStringLiteral("en-US-JennyNeural"),
          QStringLiteral("en-US-ChristopherNeural"), QStringLiteral("en-GB-RyanNeural"),
          QStringLiteral("en-GB-SoniaNeural")}},
        {QStringLiteral("pt"),
         {QStringLiteral("pt-BR-AntonioNeural"), QStringLiteral("pt-BR-FranciscaNeural"),
          QStringLiteral("pt-PT-DuarteNeural"), QStringLiteral("pt-PT-RaquelNeural")}},
        {QStringLiteral("fr"), {QStringLiteral("fr-FR-HenriNeural"), QStringLiteral("fr-FR-DeniseNeural")}},
        {QStringLiteral("it"),
         {QStringLiteral("it-IT-DiegoNeural"), QStringLiteral("it-IT-ElsaNeural"), QStringLiteral("it-IT-IsabellaNeural")}},
        {QStringLiteral("de"),
         {QStringLiteral("de-DE-FlorianMultilingualNeural"), QStringLiteral("de-DE-SeraphinaMultilingualNeural"),
          QStringLiteral("de-DE-ConradNeural"), QStringLiteral("de-DE-KatjaNeural")}},
        {QStringLiteral("ca"), {QStringLiteral("ca-ES-EnricNeural"), QStringLiteral("ca-ES-JoanaNeural")}},
        {QStringLiteral("hu"), {QStringLiteral("hu-HU-TamasNeural"), QStringLiteral("hu-HU-NoemiNeural")}},
        {QStringLiteral("ja"), {QStringLiteral("ja-JP-KeitaNeural"), QStringLiteral("ja-JP-NanamiNeural")}},
        {QStringLiteral("ru"), {QStringLiteral("ru-RU-DmitryNeural"), QStringLiteral("ru-RU-SvetlanaNeural")}},
        {QStringLiteral("zh"), {QStringLiteral("zh-CN-YunxiNeural"), QStringLiteral("zh-CN-XiaoxiaoNeural")}},
        {QStringLiteral("ar"), {QStringLiteral("ar-SA-HamedNeural"), QStringLiteral("ar-SA-ZariyahNeural")}},
    };
    return voices.value(lang, voices.value(QStringLiteral("es")));
}

bool TtsService::edgeVoiceMatches(const QString &voice, const QString &lang)
{
    return voice.startsWith(lang + QLatin1Char('-'));
}

QStringList TtsService::espeakVoices(const QString &lang)
{
    static const QMap<QString, QStringList> voices = {
        {QStringLiteral("es"), {QStringLiteral("es-419"), QStringLiteral("es"), QStringLiteral("es-419+f3"), QStringLiteral("es+f3")}},
        {QStringLiteral("en"), {QStringLiteral("en-us"), QStringLiteral("en"), QStringLiteral("en-us+f3")}},
        {QStringLiteral("pt"), {QStringLiteral("pt-br"), QStringLiteral("pt")}},
        {QStringLiteral("fr"), {QStringLiteral("fr")}},
        {QStringLiteral("it"), {QStringLiteral("it")}},
        {QStringLiteral("de"), {QStringLiteral("de")}},
        {QStringLiteral("ca"), {QStringLiteral("ca")}},
        {QStringLiteral("hu"), {QStringLiteral("hu")}},
        {QStringLiteral("ja"), {QStringLiteral("ja")}},
        {QStringLiteral("ru"), {QStringLiteral("ru")}},
        {QStringLiteral("zh"), {QStringLiteral("cmn")}},
        {QStringLiteral("ar"), {QStringLiteral("ar")}},
    };
    return voices.value(lang, {lang});
}

QString TtsService::defaultVoice(const QString &engine, const QString &lang)
{
    if (engine == QLatin1String("edge"))
        return defaultEdgeVoices(lang).value(0);
    if (engine == QLatin1String("espeak"))
        return espeakVoices(lang).value(0);
    return {}; // piper: lo decide la lista de modelos instalados
}

QStringList TtsService::defaultPiperDirs()
{
    const QString home = QDir::homePath();
    return {home + QStringLiteral("/.local/share/piper-voices"), home + QStringLiteral("/.local/share/piper"),
            home + QStringLiteral("/piper-voices"),              QStringLiteral("/usr/share/piper-voices"),
            QStringLiteral("/usr/local/share/piper-voices"),     QStringLiteral("/opt/piper/voices"),
            QStringLiteral("/opt/essora/piper-voices")};
}

QList<QPair<QString, QString>> TtsService::scanPiperModels(const QStringList &extraDirs, const QString &lang)
{
    QList<QPair<QString, QString>> out;
    QSet<QString> seen;
    QStringList dirs = extraDirs + defaultPiperDirs();
    dirs.removeDuplicates();
    for (const QString &dir : dirs) {
        if (dir.isEmpty() || !QFileInfo(dir).isDir())
            continue;
        QDirIterator it(dir, {QStringLiteral("*.onnx")}, QDir::Files, QDirIterator::Subdirectories
                                                                          | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            const QString canon = QFileInfo(path).canonicalFilePath();
            if (seen.contains(canon))
                continue;
            if (!QFileInfo::exists(path + QStringLiteral(".json")))
                continue; // Piper necesita el .onnx.json al lado
            seen.insert(canon);
            out.append({QFileInfo(path).completeBaseName(), path});
        }
    }
    const QString prefix = lang + QLatin1Char('_');
    std::sort(out.begin(), out.end(), [&prefix](const auto &a, const auto &b) {
        const bool aes = a.first.startsWith(prefix);
        const bool bes = b.first.startsWith(prefix);
        if (aes != bes)
            return aes;
        return a.first < b.first;
    });
    return out;
}

void TtsService::fetchEdgeVoices()
{
    if (m_voiceListProc)
        return;
    const QString exe = toolPath(QStringLiteral("edge-tts"));
    if (exe.isEmpty()) {
        QString hint;
        engineAvailable(QStringLiteral("edge"), &hint);
        emit edgeVoicesFetched({}, hint);
        return;
    }
    m_voiceListProc = new QProcess(this);
    connect(m_voiceListProc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
        QProcess *p = m_voiceListProc;
        m_voiceListProc = nullptr;
        p->deleteLater();
        if (st != QProcess::NormalExit || code != 0) {
            emit edgeVoicesFetched({}, lastLines(p->readAllStandardError(), 2));
            return;
        }
        static const QRegularExpression re(
            QStringLiteral("\\b([a-z]{2,3}-[A-Za-z0-9]{2,}(?:-[A-Za-z]+)?-[A-Za-z]+Neural)\\b"));
        QStringList voices;
        auto it = re.globalMatch(QString::fromUtf8(p->readAllStandardOutput()));
        while (it.hasNext())
            voices << it.next().captured(1);
        voices.removeDuplicates();
        std::sort(voices.begin(), voices.end(), [](const QString &a, const QString &b) {
            auto rank = [](const QString &v) {
                if (v.startsWith(QLatin1String("es-AR")))
                    return 0;
                if (v.startsWith(QLatin1String("es-")))
                    return 1;
                return 2;
            };
            const int ra = rank(a), rb = rank(b);
            return ra != rb ? ra < rb : a < b;
        });
        emit edgeVoicesFetched(voices, voices.isEmpty() ? tr("edge-tts no devolvió voces.") : QString());
    });
    connect(m_voiceListProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_voiceListProc)
            return;
        m_voiceListProc->deleteLater();
        m_voiceListProc = nullptr;
        emit edgeVoicesFetched({}, tr("No se pudo ejecutar edge-tts."));
    });
    m_voiceListProc->start(exe, {QStringLiteral("--list-voices")});
}

// ------------------------------------------------------------- la cola ----

int TtsService::maxParallel() const
{
    // edge-tts es red (paralelizable); Piper/eSpeak usan CPU.
    const bool edge = !m_queue.isEmpty() && m_queue.first().settings.engine == QLatin1String("edge");
    if (edge)
        return 3;
    return std::clamp(QThread::idealThreadCount() / 2, 1, 3);
}

bool TtsService::isBusy() const
{
    return !m_queue.isEmpty() || !m_running.isEmpty();
}

bool TtsService::isQueued(const QString &key) const
{
    for (const Job &j : m_queue)
        if (j.key == key)
            return true;
    for (const Running &r : m_running)
        if (r.job.key == key)
            return true;
    return false;
}

QString TtsService::enqueue(const TtsSettings &s, const QString &text)
{
    const QString key = cacheKey(s, text);
    if (normalizeText(text).isEmpty() || isQueued(key))
        return key;
    if (QFileInfo::exists(clipPath(s, text)))
        return key;
    if (!isBusy()) {
        m_done = 0;
        m_total = 0;
        m_failures = 0;
        m_lastError.clear();
    }
    Job job;
    job.key = key;
    job.settings = s;
    job.text = normalizeText(text);
    m_queue.append(job);
    ++m_total;
    emit queueProgress(m_done, m_total);
    QTimer::singleShot(0, this, &TtsService::pump);
    return key;
}

void TtsService::cancelAll()
{
    const bool wasBusy = isBusy();
    m_queue.clear();
    const auto procs = m_running.keys();
    for (QProcess *p : procs) {
        Running r = m_running.take(p);
        p->disconnect(this);
        if (r.timeout)
            r.timeout->stop();
        p->kill();
        p->waitForFinished(1000);
        QFile::remove(r.tmpOut);
        QFile::remove(r.textFile);
        p->deleteLater();
    }
    m_done = m_total = m_failures = 0;
    if (wasBusy)
        emit queueFinished(-1, QString());
}

void TtsService::pump()
{
    while (!m_queue.isEmpty() && m_running.size() < maxParallel())
        startJob(m_queue.takeFirst());
}

void TtsService::startJob(Job job)
{
    const QString dir = cacheDir();
    QDir().mkpath(dir);
    const QString ext = clipExtension(job.settings.engine);
    const bool edge = job.settings.engine == QLatin1String("edge");
    if (edge && !job.workspace) {
        job.workspace = std::make_shared<QTemporaryDir>(dir + QStringLiteral("/edge-XXXXXX"));
        job.chunks = edgeChunks(job.text);
    }

    auto *proc = new QProcess(this);
    Running run;
    run.job = job;
    run.tmpOut = dir + QLatin1Char('/') + job.key + QStringLiteral(".part.") + ext;
    run.textFile = dir + QLatin1Char('/') + job.key + QStringLiteral(".txt");
    if (edge && job.workspace->isValid()) {
        const QString prefix = job.workspace->path() + QLatin1Char('/');
        run.tmpOut = prefix + (job.joining ? QStringLiteral("joined.mp3") : edgePartName(job.chunkIndex));
        run.textFile = prefix + (job.joining ? QStringLiteral("concat.txt") : QStringLiteral("text.txt"));
    }
    if (edge && !job.workspace->isValid()) {
        run.tmpOut.clear();
        run.textFile.clear();
    } else {
        QFile::remove(run.tmpOut);
    }

    QString program;
    QStringList args;
    bool feedStdin = false;
    const QString voice = effectiveVoice(job.settings);
    const double rate = std::clamp(job.settings.rate, 0.5, 2.0);

    const QString input = edge && !job.joining ? job.chunks.value(job.chunkIndex) : job.text;
    run.timeoutMs = job.joining ? kMinTimeoutMs : synthesisTimeout(input, rate);
    auto writeTextFile = [&]() -> bool {
        QFile tf(run.textFile);
        if (!tf.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        const QByteArray bytes = input.toUtf8();
        return tf.write(bytes) == bytes.size() && tf.flush();
    };

    QString setupError;
    if (edge && (!job.workspace->isValid() || job.chunks.isEmpty())) {
        setupError = tr("No se pudo escribir el texto temporal en %1").arg(dir);
    } else if (edge && job.joining) {
        program = toolPath(QStringLiteral("ffmpeg"));
        if (program.isEmpty()) {
            setupError = tr("No se pudo ejecutar «%1».").arg(QStringLiteral("ffmpeg"));
        } else {
            QFile list(run.textFile);
            QByteArray manifest;
            for (qsizetype i = 0; i < job.chunks.size(); ++i)
                manifest += "file '" + edgePartName(i).toUtf8() + "'\n";
            if (!list.open(QIODevice::WriteOnly | QIODevice::Truncate)
                || list.write(manifest) != manifest.size() || !list.flush())
                setupError = tr("No se pudo escribir el texto temporal en %1").arg(dir);
            args = {QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("concat"),
                    QStringLiteral("-safe"), QStringLiteral("1"), QStringLiteral("-i"), run.textFile,
                    QStringLiteral("-map"), QStringLiteral("0:a:0"), QStringLiteral("-c:a"),
                    QStringLiteral("copy"), run.tmpOut};
        }
    } else if (edge) {
        program = toolPath(QStringLiteral("edge-tts"));
        const int pct = qRound((rate - 1.0) * 100.0);
        // Importante: "--rate=-10%" en un solo argumento; "--rate -10%" lo rechaza argparse.
        const QString rateArg = QStringLiteral("--rate=%1%2%").arg(pct >= 0 ? QStringLiteral("+") : QString()).arg(pct);
        if (!writeTextFile())
            setupError = tr("No se pudo escribir el texto temporal en %1").arg(dir);
        args = {QStringLiteral("--file"), run.textFile, QStringLiteral("--voice"), voice, rateArg,
                QStringLiteral("--write-media"), run.tmpOut};
    } else if (job.settings.engine == QLatin1String("piper")) {
        if (voice.isEmpty() || !QFileInfo::exists(voice)) {
            setupError = tr("No se encontró el modelo de Piper: %1").arg(voice.isEmpty() ? tr("(ninguno)") : voice);
        }
        program = toolPath(QStringLiteral("piper"));
        if (program.isEmpty())
            program = toolPath(QStringLiteral("piper-tts"));
        if (program.isEmpty()) {
            program = QStringLiteral("python3");
            args << QStringLiteral("-m") << QStringLiteral("piper");
        }
        args << QStringLiteral("--model") << voice << QStringLiteral("--length_scale")
             << QString::number(1.0 / rate, 'f', 3) << QStringLiteral("--output_file") << run.tmpOut;
        feedStdin = true;
    } else { // espeak
        program = toolPath(QStringLiteral("espeak-ng"));
        if (program.isEmpty())
            program = toolPath(QStringLiteral("espeak"));
        if (!writeTextFile())
            setupError = tr("No se pudo escribir el texto temporal en %1").arg(dir);
        args = {QStringLiteral("-v"), voice, QStringLiteral("-s"), QString::number(qRound(170 * rate)),
                QStringLiteral("-w"), run.tmpOut, QStringLiteral("-f"), run.textFile};
    }

    if (program.isEmpty() && setupError.isEmpty()) {
        engineAvailable(job.settings.engine, &setupError);
        if (setupError.isEmpty())
            setupError = tr("No se pudo ejecutar «%1».").arg(job.settings.engine);
    }
    if (!setupError.isEmpty())
        run.retryable = false;

    run.timeout = new QTimer(proc);
    run.timeout->setSingleShot(true);
    m_running.insert(proc, run);

    if (!setupError.isEmpty()) {
        QTimer::singleShot(0, this, [this, proc, setupError]() { finishJob(proc, false, setupError); });
        return;
    }

    connect(run.timeout, &QTimer::timeout, this, [this, proc]() {
        if (!m_running.contains(proc))
            return;
        m_running[proc].timedOut = true;
        proc->kill();
    });
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus st) {
        if (!m_running.contains(proc))
            return;
        const Running &r = m_running[proc];
        if (r.timedOut) {
            finishJob(proc, false, tr("Tiempo de espera agotado (%1 s).").arg(r.timeoutMs / 1000));
            return;
        }
        if (st != QProcess::NormalExit || code != 0) {
            const QByteArray raw = proc->readAllStandardError();
            QString err = r.job.joining ? QString() : friendlyError(r.job.settings.engine, raw);
            if (err.isEmpty())
                err = lastLines(raw, 3);
            if (err.isEmpty())
                err = tr("El motor de voz terminó con código %1.").arg(code);
            finishJob(proc, false, err);
            return;
        }
        finishJob(proc, true, QString());
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, program](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_running.contains(proc)) {
            m_running[proc].retryable = false;
            finishJob(proc, false, tr("No se pudo ejecutar «%1».").arg(program));
        }
    });
    if (feedStdin) {
        const QByteArray payload = job.text.toUtf8() + '\n';
        connect(proc, &QProcess::started, proc, [proc, payload]() {
            proc->write(payload);
            proc->closeWriteChannel();
        });
    }

    proc->setProcessChannelMode(QProcess::SeparateChannels);
    run.timeout->start(run.timeoutMs);
    proc->start(program, args);
    if (m_running.contains(proc) && edge && !job.joining && job.chunks.size() > 1)
        emit chunkProgress(int(job.chunkIndex + 1), int(job.chunks.size()), job.attempt);
}

void TtsService::finishJob(QProcess *proc, bool ok, const QString &error)
{
    if (!m_running.contains(proc))
        return;
    Running r = m_running.take(proc);
    if (r.timeout)
        r.timeout->stop();
    proc->disconnect(this);
    proc->deleteLater();
    QFile::remove(r.textFile);

    QString err = error;
    qint64 dur = -1;
    if (ok) {
        const auto probe = MediaTools::probe(r.tmpOut, 6000);
        dur = probe.ok && probe.hasAudio ? probe.durationMs : -1;
        if (dur <= 0) {
            ok = false;
            err = tr("El motor de voz no generó audio válido.");
        }
    }
    const bool edge = r.job.settings.engine == QLatin1String("edge");
    if (edge && !r.job.joining) {
        if (!ok && r.retryable && r.job.attempt < kEdgeAttempts) {
            QFile::remove(r.tmpOut);
            ++r.job.attempt;
            // Keep the logical voice queued and all completed blocks intact.
            m_queue.prepend(r.job);
            // The retry gets its own process and timeout. Defer to avoid re-entering QProcess signals.
            QTimer::singleShot(0, this, &TtsService::pump);
            return;
        }
        if (ok && r.job.chunks.size() > 1) {
            if (r.job.chunkIndex + 1 < r.job.chunks.size()) {
                ++r.job.chunkIndex;
                r.job.attempt = 1;
            } else {
                r.job.joining = true;
            }
            m_queue.prepend(r.job);
            QTimer::singleShot(0, this, &TtsService::pump);
            return;
        }
        if (!ok && r.job.chunks.size() > 1)
            err = QStringLiteral("[%1/%2] %3").arg(r.job.chunkIndex + 1).arg(r.job.chunks.size()).arg(err);
    }
    if (ok) {
        const QString base = cacheDir() + QLatin1Char('/') + r.job.key;
        const QString finalPath = base + QLatin1Char('.') + clipExtension(r.job.settings.engine);
        QFile::remove(finalPath);
        if (!QFile::rename(r.tmpOut, finalPath)) {
            ok = false;
            err = tr("No se pudo mover el clip a la caché.");
        } else {
            QFile meta(base + QStringLiteral(".ms"));
            if (meta.open(QIODevice::WriteOnly | QIODevice::Truncate))
                meta.write(QByteArray::number(dur));
        }
    }
    if (!ok)
        QFile::remove(r.tmpOut);

    ++m_done;
    if (ok) {
        emit clipReady(r.job.key, dur);
    } else {
        ++m_failures;
        m_lastError = err;
        emit clipFailed(r.job.key, err);
    }
    emit queueProgress(m_done, m_total);

    if (!isBusy()) {
        const int failures = m_failures;
        const QString last = m_lastError;
        m_done = m_total = m_failures = 0;
        m_lastError.clear();
        emit queueFinished(failures, last);
    } else {
        pump();
    }
}
