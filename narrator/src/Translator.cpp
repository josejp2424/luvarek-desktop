// SPDX-License-Identifier: GPL-3.0-or-later
#include "Translator.h"
#include "Project.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

namespace {
constexpr int kDeeplChunk = 50;
constexpr int kLlmChunk = 30;
constexpr int kTimeoutMs = 180000;

QString lower(const QString &langCode)
{
    return Lang::name(langCode).toLower();
}
} // namespace

// ==========================================================================
//  Configuración
// ==========================================================================

TranslatorConfig TranslatorConfig::load()
{
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    TranslatorConfig c;
    c.provider = st.value(QStringLiteral("translate/provider"), c.provider).toString();
    c.deeplKey = st.value(QStringLiteral("translate/deeplKey")).toString();
    c.llmUrl = st.value(QStringLiteral("translate/llmUrl"), c.llmUrl).toString();
    c.llmKey = st.value(QStringLiteral("translate/llmKey")).toString();
    c.llmModel = st.value(QStringLiteral("translate/llmModel")).toString();
    c.autoTranslate = st.value(QStringLiteral("translate/auto"), true).toBool();
    return c;
}

void TranslatorConfig::save() const
{
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    st.setValue(QStringLiteral("translate/provider"), provider);
    st.setValue(QStringLiteral("translate/deeplKey"), deeplKey);
    st.setValue(QStringLiteral("translate/llmUrl"), llmUrl);
    st.setValue(QStringLiteral("translate/llmKey"), llmKey);
    st.setValue(QStringLiteral("translate/llmModel"), llmModel);
    st.setValue(QStringLiteral("translate/auto"), autoTranslate);
    st.sync();
    // Hay claves de API: que el archivo sólo lo lea el usuario
    QFile::setPermissions(st.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

QString TranslatorConfig::describe() const
{
    if (provider == QLatin1String("deepl"))
        return QObject::tr("DeepL");
    if (provider == QLatin1String("llm"))
        return QObject::tr("IA por API (%1 en %2)").arg(llmModel, QUrl(llmUrl).host());
    return QObject::tr("IA externa (copiar y pegar)");
}

// ==========================================================================
//  Texto para la IA
// ==========================================================================

namespace TranslationText {

QString instructions(const QString &srcLang, const QString &dstLang)
{
    return QObject::tr(
               "Traducí del %1 al %2 el guion de narración de un video tutorial de Linux (Essora / Luvarek).\n"
               "Reglas:\n"
               "1. Traducción natural y clara, pensada para ser leída en voz alta por un sintetizador de voz.\n"
               "2. Cada frase va en su propia línea, con su número entre corchetes y en el mismo orden. "
               "No unas, partas ni omitas frases.\n"
               "3. No traduzcas nombres propios de programas, menús, comandos, rutas ni teclas "
               "(por ejemplo: Essora, Luvarek, ROX-Filer2, JWM, Super+V).\n"
               "4. Si una línea indica (máx. N s), la traducción leída en voz alta tiene que entrar en ese "
               "tiempo: preferí frases cortas y directas.\n"
               "5. Respondé SOLO con las líneas numeradas, sin comentarios. No incluyas la indicación de tiempo.")
        .arg(lower(srcLang), lower(dstLang));
}

QString numberedList(const QList<TranslationItem> &items)
{
    QStringList lines;
    for (const TranslationItem &it : items) {
        QString l = QStringLiteral("[%1] ").arg(it.number);
        if (it.maxSeconds > 0)
            l += QStringLiteral("(máx. %1 s) ").arg(it.maxSeconds, 0, 'f', 1);
        l += QString(it.text).simplified();
        lines << l;
    }
    return lines.join(QLatin1Char('\n'));
}

QString buildPrompt(const QList<TranslationItem> &items, const QString &srcLang, const QString &dstLang)
{
    return instructions(srcLang, dstLang) + QStringLiteral("\n\n") + numberedList(items) + QLatin1Char('\n');
}

QMap<int, QString> parseNumbered(const QString &text)
{
    static const QRegularExpression itemRe(
        QStringLiteral("^\\s*(?:\\[(\\d+)\\]|(\\d+)[.):\\-]\\s)\\s*(?:\\((?:m[aá]x\\.?)[^)]*\\)\\s*)?(.*)$"),
        QRegularExpression::CaseInsensitiveOption);
    QMap<int, QString> out;
    int current = -1;
    const QStringList lines = QString(text).replace(QStringLiteral("\r\n"), QStringLiteral("\n")).split(QLatin1Char('\n'));
    for (QString line : lines) {
        // Un bloque de código o una línea en blanco cierran la frase en curso:
        // así un comentario final de la IA no se pega a la última traducción.
        if (line.trimmed().startsWith(QLatin1String("```")) || line.trimmed().isEmpty()) {
            current = -1;
            continue;
        }
        line.remove(QStringLiteral("**"));
        line = line.trimmed();
        if (line.startsWith(QLatin1String("- ")) || line.startsWith(QLatin1String("* ")))
            line = line.mid(2).trimmed();
        const QRegularExpressionMatch m = itemRe.match(line);
        if (m.hasMatch()) {
            current = (m.captured(1).isEmpty() ? m.captured(2) : m.captured(1)).toInt();
            out[current] = m.captured(3).trimmed();
        } else if (current >= 0) {
            out[current] += QLatin1Char(' ') + line; // continuación de la frase anterior
        }
    }
    static const QString quotes = QStringLiteral("\"“”«»'");
    for (auto it = out.begin(); it != out.end(); ++it) {
        QString t = it.value().simplified();
        if (t.size() >= 2 && quotes.contains(t.front()) && quotes.contains(t.back()))
            t = t.mid(1, t.size() - 2).trimmed();
        it.value() = t;
    }
    // Descarta entradas vacías
    for (auto it = out.begin(); it != out.end();) {
        if (it.value().isEmpty())
            it = out.erase(it);
        else
            ++it;
    }
    return out;
}

} // namespace TranslationText

// ==========================================================================
//  Traductor por API
// ==========================================================================

Translator::Translator(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

Translator::~Translator()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
}

void Translator::translate(const TranslatorConfig &cfg, const QList<TranslationItem> &items, const QString &srcLang,
                           const QString &dstLang)
{
    if (m_busy) {
        emit finished({}, tr("Ya hay una traducción en curso."));
        return;
    }
    m_cfg = cfg;
    m_src = srcLang;
    m_dst = dstLang;
    m_results.clear();
    m_warnings.clear();
    m_chunks.clear();
    m_done = 0;
    m_total = static_cast<int>(items.size());

    QString err;
    if (cfg.provider == QLatin1String("deepl") && cfg.deeplKey.trimmed().isEmpty())
        err = tr("Falta la clave de DeepL (menú Traducción → Configurar traductor).");
    else if (cfg.provider == QLatin1String("llm") && (cfg.llmUrl.trimmed().isEmpty() || cfg.llmModel.trimmed().isEmpty()))
        err = tr("Falta la URL o el modelo de la IA (menú Traducción → Configurar traductor).");
    else if (!cfg.automatic())
        err = tr("El traductor configurado es manual: usá «Traducir con IA externa».");
    if (!err.isEmpty() || items.isEmpty()) {
        emit finished({}, err);
        return;
    }

    const int chunk = cfg.provider == QLatin1String("deepl") ? kDeeplChunk : kLlmChunk;
    for (int i = 0; i < items.size(); i += chunk)
        m_chunks.append(items.mid(i, chunk));
    m_busy = true;
    emit progress(0, m_total);
    nextChunk();
}

void Translator::cancel()
{
    if (!m_busy)
        return;
    m_chunks.clear();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    finish(tr("Traducción cancelada."));
}

void Translator::nextChunk()
{
    if (m_chunks.isEmpty()) {
        finish(m_warnings.join(QLatin1Char('\n')));
        return;
    }
    const QList<TranslationItem> chunk = m_chunks.takeFirst();
    if (m_cfg.provider == QLatin1String("deepl"))
        sendDeepl(chunk);
    else
        sendLlm(chunk);
}

void Translator::sendDeepl(const QList<TranslationItem> &chunk)
{
    QString url = qEnvironmentVariable("LUVAREK_DEEPL_URL");
    if (url.isEmpty())
        url = m_cfg.deeplKey.trimmed().endsWith(QLatin1String(":fx"))
                  ? QStringLiteral("https://api-free.deepl.com/v2/translate")
                  : QStringLiteral("https://api.deepl.com/v2/translate");
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", "DeepL-Auth-Key " + m_cfg.deeplKey.trimmed().toUtf8());
    req.setTransferTimeout(kTimeoutMs);

    QJsonArray texts;
    for (const TranslationItem &it : chunk)
        texts.append(it.text);
    QJsonObject body;
    body.insert(QStringLiteral("text"), texts);
    body.insert(QStringLiteral("source_lang"), m_src.toUpper());
    body.insert(QStringLiteral("target_lang"), Lang::info(m_dst).deepl);
    body.insert(QStringLiteral("preserve_formatting"), true);

    m_reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, chunk]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            finish(httpError(reply, data, QStringLiteral("deepl")));
            return;
        }
        const QJsonArray arr = QJsonDocument::fromJson(data).object().value(QStringLiteral("translations")).toArray();
        if (arr.size() != chunk.size()) {
            finish(arr.isEmpty() ? tr("DeepL devolvió una respuesta inesperada.")
                                 : tr("DeepL devolvió %1 de %2 frases.").arg(arr.size()).arg(chunk.size()));
            return;
        }
        for (int i = 0; i < chunk.size(); ++i)
            m_results.insert(chunk.at(i).number, arr.at(i).toObject().value(QStringLiteral("text")).toString().trimmed());
        m_done += static_cast<int>(chunk.size());
        emit progress(m_done, m_total);
        nextChunk();
    });
}

void Translator::sendLlm(const QList<TranslationItem> &chunk)
{
    QString base = m_cfg.llmUrl.trimmed();
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    if (!base.endsWith(QLatin1String("/chat/completions")))
        base += QStringLiteral("/chat/completions");
    QNetworkRequest req{QUrl(base)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_cfg.llmKey.trimmed().isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_cfg.llmKey.trimmed().toUtf8());
    req.setTransferTimeout(kTimeoutMs);

    QJsonArray messages;
    messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                                {QStringLiteral("content"), TranslationText::instructions(m_src, m_dst)}});
    messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                {QStringLiteral("content"), TranslationText::numberedList(chunk)}});
    QJsonObject body;
    body.insert(QStringLiteral("model"), m_cfg.llmModel.trimmed());
    body.insert(QStringLiteral("temperature"), 0.2);
    body.insert(QStringLiteral("stream"), false);
    body.insert(QStringLiteral("messages"), messages);

    m_reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, chunk]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            finish(httpError(reply, data, QStringLiteral("llm")));
            return;
        }
        const QJsonArray choices = QJsonDocument::fromJson(data).object().value(QStringLiteral("choices")).toArray();
        const QString content = choices.isEmpty()
                                    ? QString()
                                    : choices.first().toObject().value(QStringLiteral("message")).toObject()
                                          .value(QStringLiteral("content")).toString();
        if (content.trimmed().isEmpty()) {
            finish(tr("La IA devolvió una respuesta vacía o con un formato desconocido."));
            return;
        }
        const QMap<int, QString> parsed = TranslationText::parseNumbered(content);
        QStringList missing;
        for (const TranslationItem &it : chunk) {
            if (parsed.contains(it.number))
                m_results.insert(it.number, parsed.value(it.number));
            else
                missing << QString::number(it.number);
        }
        if (!missing.isEmpty())
            m_warnings << tr("La IA no devolvió las frases %1.").arg(missing.join(QStringLiteral(", ")));
        m_done += static_cast<int>(chunk.size());
        emit progress(m_done, m_total);
        nextChunk();
    });
}

void Translator::finish(const QString &error)
{
    m_busy = false;
    m_reply = nullptr;
    m_chunks.clear();
    const QMap<int, QString> results = m_results;
    emit finished(results, error);
}

QString Translator::httpError(QNetworkReply *reply, const QByteArray &body, const QString &provider)
{
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QString detail = QString::fromUtf8(body).simplified();
    if (detail.size() > 300)
        detail = detail.left(300) + QStringLiteral("…");

    if (code == 0) {
        if (reply->error() == QNetworkReply::ConnectionRefusedError)
            return tr("No hay ningún servidor escuchando en %1. Si usás Ollama o LM Studio, "
                      "comprobá que esté abierto.").arg(reply->url().toString());
        if (reply->error() == QNetworkReply::OperationCanceledError)
            return tr("Se agotó el tiempo de espera de la traducción.");
        return tr("No se pudo conectar: %1").arg(reply->errorString());
    }
    if (provider == QLatin1String("deepl")) {
        if (code == 403)
            return tr("DeepL rechazó la clave (403). Revisala en Configurar traductor.");
        if (code == 456)
            return tr("Se agotó la cuota mensual de DeepL (456).");
        if (code == 400)
            return tr("DeepL no aceptó el pedido (400). Puede que no soporte ese idioma.\n%1").arg(detail);
    } else {
        if (code == 401 || code == 403)
            return tr("La API rechazó la clave (%1). Revisala en Configurar traductor.").arg(code);
        if (code == 404)
            return tr("La API respondió 404: revisá la URL y el nombre del modelo.\n%1").arg(detail);
    }
    if (code == 429)
        return tr("Demasiadas solicitudes (429). Esperá un momento y probá de nuevo.");
    return tr("Error HTTP %1: %2").arg(code).arg(detail.isEmpty() ? reply->errorString() : detail);
}
