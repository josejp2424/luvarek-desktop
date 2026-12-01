// SPDX-License-Identifier: GPL-3.0-or-later
#include "Project.h"
#include "MediaTools.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

// ==========================================================================
//  Idiomas
// ==========================================================================

namespace Lang {

const QList<Info> &all()
{
    static const QList<Info> list = {
        {QStringLiteral("es"), QObject::tr("Español"), QStringLiteral("spa"), QStringLiteral("ES")},
        {QStringLiteral("en"), QObject::tr("Inglés"), QStringLiteral("eng"), QStringLiteral("EN-US")},
        {QStringLiteral("pt"), QObject::tr("Portugués"), QStringLiteral("por"), QStringLiteral("PT-BR")},
        {QStringLiteral("fr"), QObject::tr("Francés"), QStringLiteral("fre"), QStringLiteral("FR")},
        {QStringLiteral("it"), QObject::tr("Italiano"), QStringLiteral("ita"), QStringLiteral("IT")},
        {QStringLiteral("de"), QObject::tr("Alemán"), QStringLiteral("ger"), QStringLiteral("DE")},
        {QStringLiteral("ca"), QObject::tr("Catalán"), QStringLiteral("cat"), QStringLiteral("CA")},
        {QStringLiteral("hu"), QObject::tr("Húngaro"), QStringLiteral("hun"), QStringLiteral("HU")},
        {QStringLiteral("ja"), QObject::tr("Japonés"), QStringLiteral("jpn"), QStringLiteral("JA")},
        {QStringLiteral("ru"), QObject::tr("Ruso"), QStringLiteral("rus"), QStringLiteral("RU")},
        {QStringLiteral("zh"), QObject::tr("Chino"), QStringLiteral("chi"), QStringLiteral("ZH-HANS")},
        {QStringLiteral("ar"), QObject::tr("Árabe"), QStringLiteral("ara"), QStringLiteral("AR")},
    };
    return list;
}

Info info(const QString &code)
{
    for (const Info &i : all())
        if (i.code == code)
            return i;
    return Info{code, code, QStringLiteral("und"), code.toUpper()};
}

QString name(const QString &code) { return info(code).name; }
QString iso3(const QString &code) { return info(code).iso3; }

} // namespace Lang

// ==========================================================================

namespace ProjectIO {

void sortSegments(QList<Segment> &segs)
{
    std::stable_sort(segs.begin(), segs.end(),
                     [](const Segment &a, const Segment &b) { return a.startMs < b.startMs; });
}

qint64 estimateSpeechMs(const QString &text, double rate)
{
    if (rate <= 0.0)
        rate = 1.0;
    if (text.trimmed().isEmpty())
        return 0;
    int cjk = 0;
    for (const QChar c : text) {
        const ushort u = c.unicode();
        if ((u >= 0x3040 && u <= 0x30FF) || (u >= 0x4E00 && u <= 0x9FFF))
            ++cjk;
    }
    const double charsPerSec = (cjk * 2 > text.size()) ? 6.0 : 14.5;
    const double secs = (text.size() / charsPerSec) / rate + 0.35;
    return static_cast<qint64>(secs * 1000.0);
}

QList<SegmentTiming> computeTimings(const QList<Segment> &segs, const QStringList &texts,
                                    const QList<qint64> &clipMs, double rate, qint64 videoMs,
                                    bool autoFit, double maxTempo)
{
    QList<SegmentTiming> out;
    out.reserve(segs.size());
    for (int i = 0; i < segs.size(); ++i) {
        SegmentTiming t;
        const QString text = texts.value(i);
        t.missingText = text.trimmed().isEmpty();
        t.clipMs = t.missingText ? -1 : clipMs.value(i, -1);
        t.estimatedMs = estimateSpeechMs(text, rate);
        t.estimated = (t.clipMs <= 0);
        const qint64 dur = t.estimated ? t.estimatedMs : t.clipMs;

        qint64 available = -1;
        if (i + 1 < segs.size())
            available = segs.at(i + 1).startMs - segs.at(i).startMs - kGapMs;
        else if (videoMs > 0)
            available = videoMs - segs.at(i).startMs;

        if (autoFit && !t.estimated && available > 0 && dur > available) {
            const double needed = static_cast<double>(dur) / static_cast<double>(available);
            t.tempo = std::min(needed, std::max(1.0, maxTempo));
        }
        t.effectiveMs = static_cast<qint64>(dur / t.tempo);
        t.endMs = segs.at(i).startMs + t.effectiveMs;
        if (i + 1 < segs.size())
            t.overlapMs = std::max<qint64>(0, t.endMs - segs.at(i + 1).startMs);
        if (videoMs > 0)
            t.pastEndMs = std::max<qint64>(0, t.endMs - videoMs);
        out.append(t);
    }
    return out;
}

// ------------------------------------------------------------------ JSON ----

static QJsonObject ttsToJson(const TtsSettings &s)
{
    QJsonObject o;
    o.insert(QStringLiteral("motor"), s.engine);
    o.insert(QStringLiteral("voz"), s.voice);
    o.insert(QStringLiteral("velocidad"), s.rate);
    return o;
}

static TtsSettings ttsFromJson(const QJsonObject &o)
{
    TtsSettings s;
    s.engine = o.value(QStringLiteral("motor")).toString(QStringLiteral("edge"));
    s.voice = o.value(QStringLiteral("voz")).toString();
    s.rate = o.value(QStringLiteral("velocidad")).toDouble(1.0);
    return s;
}

bool loadJson(const QString &path, ProjectData &out, QString &err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        err = f.errorString();
        return false;
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        err = QObject::tr("JSON inválido: %1 (posición %2)").arg(pe.errorString()).arg(pe.offset);
        return false;
    }

    out = ProjectData{};
    QJsonArray segArr;
    if (doc.isArray()) {
        // Formato 0.1.x: arreglo plano [{inicio_ms, texto}]
        segArr = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject root = doc.object();
        segArr = root.value(QStringLiteral("segmentos")).toArray();

        const QString abs = root.value(QStringLiteral("video")).toString();
        const QString rel = root.value(QStringLiteral("video_relativo")).toString();
        if (!abs.isEmpty() && QFileInfo::exists(abs)) {
            out.videoPath = abs;
        } else if (!rel.isEmpty()) {
            const QString cand = QFileInfo(path).absoluteDir().absoluteFilePath(rel);
            out.videoPath = QFileInfo::exists(cand) ? cand : abs;
        } else {
            out.videoPath = abs;
        }

        out.srcLang = root.value(QStringLiteral("idioma_guion")).toString(QStringLiteral("es"));
        out.narrLang = root.value(QStringLiteral("idioma_voz")).toString(out.srcLang);
        out.targetLang = root.value(QStringLiteral("idioma_traduccion")).toString(QStringLiteral("en"));

        // v3: una voz por idioma
        const QJsonObject voces = root.value(QStringLiteral("voces")).toObject();
        for (auto it = voces.begin(); it != voces.end(); ++it)
            out.voices.insert(it.key(), ttsFromJson(it.value().toObject()));
        // v2: una sola voz (la del idioma del guion)
        const QJsonObject voz = root.value(QStringLiteral("voz")).toObject();
        if (!voz.isEmpty() && !out.voices.contains(out.srcLang))
            out.voices.insert(out.srcLang, ttsFromJson(voz));
        out.hasSettings = true;
    } else {
        err = QObject::tr("El archivo no contiene un guion reconocible.");
        return false;
    }

    for (const QJsonValue &v : segArr) {
        const QJsonObject o = v.toObject();
        Segment s;
        s.startMs = static_cast<qint64>(o.value(QStringLiteral("inicio_ms")).toDouble());
        s.text = o.value(QStringLiteral("texto")).toString().trimmed();
        const QJsonObject tr = o.value(QStringLiteral("traducciones")).toObject();
        for (auto it = tr.begin(); it != tr.end(); ++it) {
            const QString t = it.value().toString().trimmed();
            if (!t.isEmpty())
                s.tr.insert(it.key(), t);
        }
        if (!s.text.isEmpty() || !s.tr.isEmpty())
            out.segments.append(s);
    }
    sortSegments(out.segments);
    return true;
}

bool saveJson(const QString &path, const ProjectData &data, QString &err)
{
    QJsonObject root;
    root.insert(QStringLiteral("formato"), QStringLiteral("luvarek-narrator"));
    root.insert(QStringLiteral("version"), 3);
    if (!data.videoPath.isEmpty()) {
        root.insert(QStringLiteral("video"), data.videoPath);
        root.insert(QStringLiteral("video_relativo"),
                    QFileInfo(path).absoluteDir().relativeFilePath(data.videoPath));
    }
    root.insert(QStringLiteral("idioma_guion"), data.srcLang);
    root.insert(QStringLiteral("idioma_voz"), data.narrLang);
    root.insert(QStringLiteral("idioma_traduccion"), data.targetLang);

    QJsonObject voces;
    for (auto it = data.voices.begin(); it != data.voices.end(); ++it)
        voces.insert(it.key(), ttsToJson(it.value()));
    root.insert(QStringLiteral("voces"), voces);
    // Compatibilidad con la 0.2.x: la voz del idioma del guion
    if (data.voices.contains(data.srcLang))
        root.insert(QStringLiteral("voz"), ttsToJson(data.voices.value(data.srcLang)));

    QJsonArray arr;
    for (const Segment &s : data.segments) {
        QJsonObject o;
        o.insert(QStringLiteral("inicio_ms"), static_cast<double>(s.startMs));
        o.insert(QStringLiteral("texto"), s.text);
        if (!s.tr.isEmpty()) {
            QJsonObject tr;
            for (auto it = s.tr.begin(); it != s.tr.end(); ++it)
                if (!it.value().isEmpty())
                    tr.insert(it.key(), it.value());
            o.insert(QStringLiteral("traducciones"), tr);
        }
        arr.append(o);
    }
    root.insert(QStringLiteral("segmentos"), arr);

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        err = f.errorString();
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        err = f.errorString();
        return false;
    }
    return true;
}

// ------------------------------------------------------------------- SRT ----

bool loadSrt(const QString &path, QList<Segment> &out, QString &err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        err = f.errorString();
        return false;
    }
    QString content = QString::fromUtf8(f.readAll());
    if (content.startsWith(QChar(0xFEFF)))
        content.remove(0, 1);
    content.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    content.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    static const QRegularExpression blockSep(QStringLiteral("\\n[ \\t]*\\n"));
    static const QRegularExpression timeRe(
        QStringLiteral("(\\d+):(\\d{1,2}):(\\d{1,2})[,.](\\d{1,3})\\s*-->"));
    static const QRegularExpression tagRe(QStringLiteral("<[^>]+>|\\{\\\\[^}]*\\}"));

    out.clear();
    const QStringList blocks = content.split(blockSep, Qt::SkipEmptyParts);
    for (const QString &block : blocks) {
        const QStringList lines = block.split(QLatin1Char('\n'));
        int timeLine = -1;
        QRegularExpressionMatch m;
        for (int i = 0; i < lines.size() && i < 3; ++i) {
            m = timeRe.match(lines.at(i));
            if (m.hasMatch()) {
                timeLine = i;
                break;
            }
        }
        if (timeLine < 0)
            continue;
        QString frac = m.captured(4);
        while (frac.size() < 3)
            frac += QLatin1Char('0');
        const qint64 ms = m.captured(1).toLongLong() * 3600000 + m.captured(2).toLongLong() * 60000
                          + m.captured(3).toLongLong() * 1000 + frac.toLongLong();
        QStringList textLines;
        for (int i = timeLine + 1; i < lines.size(); ++i) {
            const QString t = lines.at(i).trimmed();
            if (!t.isEmpty())
                textLines << t;
        }
        QString text = textLines.join(QLatin1Char(' '));
        text.remove(tagRe);
        text = text.simplified();
        if (!text.isEmpty()) {
            Segment s;
            s.startMs = ms;
            s.text = text;
            out.append(s);
        }
    }
    if (out.isEmpty()) {
        err = QObject::tr("No se encontraron subtítulos válidos en el archivo.");
        return false;
    }
    sortSegments(out);
    return true;
}

bool saveSrt(const QString &path, const QList<Segment> &segs, const QList<qint64> &endsMs,
             const QString &lang, const QString &srcLang, QString &err)
{
    QString text;
    int n = 0;
    for (int i = 0; i < segs.size(); ++i) {
        const QString line = segs.at(i).textIn(lang, srcLang);
        if (line.trimmed().isEmpty())
            continue;
        const qint64 start = segs.at(i).startMs;
        const qint64 end = (i < endsMs.size()) ? endsMs.at(i) : start + 3000;
        text += QString::number(++n) + QLatin1Char('\n');
        text += MediaTools::formatSrt(start) + QStringLiteral(" --> ") + MediaTools::formatSrt(end)
                + QLatin1Char('\n');
        text += line + QStringLiteral("\n\n");
    }
    if (n == 0) {
        err = QObject::tr("No hay texto en %1 para generar subtítulos.").arg(Lang::name(lang));
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        err = f.errorString();
        return false;
    }
    f.write(text.toUtf8());
    if (!f.commit()) {
        err = f.errorString();
        return false;
    }
    return true;
}

QList<qint64> subtitleEnds(const QList<Segment> &segs, const QList<SegmentTiming> &timings, qint64 videoMs)
{
    QList<qint64> ends;
    for (int i = 0; i < segs.size(); ++i) {
        const qint64 start = segs.at(i).startMs;
        qint64 end = start + std::max<qint64>(1500, timings.value(i).effectiveMs + 300);
        if (i + 1 < segs.size())
            end = std::min(end, segs.at(i + 1).startMs - 40);
        if (videoMs > 0)
            end = std::min(end, videoMs);
        if (end <= start)
            end = start + 500;
        ends.append(end);
    }
    return ends;
}

} // namespace ProjectIO
