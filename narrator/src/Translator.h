// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — traducción del guion
//
//  * "manual": se copia el guion con instrucciones para pegarlo en una IA
//    (Claude, ChatGPT…) y se pega la respuesta. Sin instalar nada.
//  * "deepl":  API de DeepL (clave gratuita o paga).
//  * "llm":    cualquier API compatible con OpenAI (/chat/completions):
//              Ollama o LM Studio locales (sin Internet), OpenAI, OpenRouter…
#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;

struct TranslatorConfig {
    QString provider = QStringLiteral("manual"); // manual | deepl | llm
    QString deeplKey;
    QString llmUrl = QStringLiteral("http://localhost:11434/v1");
    QString llmKey;
    QString llmModel;
    bool autoTranslate = true; // traducir solo al agregar una frase (si el proveedor es automático)

    static TranslatorConfig load();
    void save() const;
    bool automatic() const { return provider == QLatin1String("deepl") || provider == QLatin1String("llm"); }
    QString describe() const;
};

// Una frase a traducir: número visible (fila de la tabla), texto y pista de duración.
struct TranslationItem {
    int number = 0;
    QString text;
    double maxSeconds = -1.0; // tiempo disponible hasta la frase siguiente (-1 = sin límite)
};

namespace TranslationText {

// Instrucciones + lista numerada, listas para pegar en una IA.
QString buildPrompt(const QList<TranslationItem> &items, const QString &srcLang, const QString &dstLang);
// Solo las instrucciones (mensaje de sistema para el modo API).
QString instructions(const QString &srcLang, const QString &dstLang);
// Solo la lista numerada.
QString numberedList(const QList<TranslationItem> &items);
// Lee "[3] texto", "3. texto", "3) texto"… Tolera ``` y **negritas** y líneas partidas.
QMap<int, QString> parseNumbered(const QString &text);

} // namespace TranslationText

class Translator : public QObject {
    Q_OBJECT

public:
    explicit Translator(QObject *parent = nullptr);
    ~Translator() override;

    bool isBusy() const { return m_busy; }

    // Traduce los ítems (por número). Emite finished con lo que se pudo traducir.
    void translate(const TranslatorConfig &cfg, const QList<TranslationItem> &items, const QString &srcLang,
                   const QString &dstLang);
    void cancel();

signals:
    void progress(int done, int total);
    void finished(const QMap<int, QString> &results, const QString &error);

private:
    void nextChunk();
    void sendDeepl(const QList<TranslationItem> &chunk);
    void sendLlm(const QList<TranslationItem> &chunk);
    void finish(const QString &error);
    static QString httpError(QNetworkReply *reply, const QByteArray &body, const QString &provider);

    QNetworkAccessManager *m_nam;
    QPointer<QNetworkReply> m_reply;
    TranslatorConfig m_cfg;
    QString m_src;
    QString m_dst;
    QList<QList<TranslationItem>> m_chunks;
    int m_total = 0;
    int m_done = 0;
    QMap<int, QString> m_results;
    QStringList m_warnings;
    bool m_busy = false;
};
