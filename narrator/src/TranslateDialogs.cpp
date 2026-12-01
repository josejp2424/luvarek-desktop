// SPDX-License-Identifier: GPL-3.0-or-later
#include "TranslateDialogs.h"
#include "Project.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QVBoxLayout>

// ==========================================================================
//  IA externa (copiar / pegar)
// ==========================================================================

AiTranslateDialog::AiTranslateDialog(const QList<TranslationItem> &all, const QList<TranslationItem> &missing,
                                     const QString &srcLang, const QString &dstLang, QWidget *parent)
    : QDialog(parent)
    , m_all(all)
    , m_missing(missing)
    , m_src(srcLang)
    , m_dst(dstLang)
{
    setWindowTitle(tr("Traducir al %1 con IA").arg(Lang::name(dstLang).toLower()));
    resize(640, 560);
    auto *lay = new QVBoxLayout(this);

    auto *intro = new QLabel(tr("Usá la IA que prefieras (Claude, ChatGPT, Gemini…). El programa arma las "
                                "instrucciones y el guion numerado; vos pegás la respuesta y se acomoda sola en "
                                "cada frase."));
    intro->setWordWrap(true);
    lay->addWidget(intro);

    // --- Paso 1 ---
    auto *step1 = new QGroupBox(tr("1. Copiar el guion"));
    auto *s1 = new QVBoxLayout(step1);
    m_rAll = new QRadioButton(tr("Todas las frases (%1)").arg(all.size()));
    m_rMissing = new QRadioButton(tr("Sólo las que no tienen traducción (%1)").arg(missing.size()));
    m_rMissing->setEnabled(!missing.isEmpty());
    if (!missing.isEmpty() && missing.size() < all.size())
        m_rMissing->setChecked(true);
    else
        m_rAll->setChecked(true);
    auto *copyRow = new QHBoxLayout();
    auto *copyBtn = new QPushButton(tr("Copiar instrucciones y guion"));
    copyBtn->setDefault(false);
    copyBtn->setAutoDefault(false);
    m_copied = new QLabel();
    copyRow->addWidget(copyBtn);
    copyRow->addWidget(m_copied, 1);
    s1->addWidget(m_rAll);
    s1->addWidget(m_rMissing);
    s1->addLayout(copyRow);
    lay->addWidget(step1);

    // --- Paso 2 ---
    auto *step2 = new QGroupBox(tr("2. Pegar la respuesta de la IA"));
    auto *s2 = new QVBoxLayout(step2);
    m_answer = new QPlainTextEdit();
    m_answer->setPlaceholderText(tr("[1] First sentence…\n[2] Second sentence…"));
    auto *pasteBtn = new QPushButton(tr("Pegar del portapapeles"));
    pasteBtn->setAutoDefault(false);
    m_status = new QLabel();
    m_status->setWordWrap(true);
    auto *pasteRow = new QHBoxLayout();
    pasteRow->addWidget(pasteBtn);
    pasteRow->addWidget(m_status, 1);
    s2->addWidget(m_answer, 1);
    s2->addLayout(pasteRow);
    lay->addWidget(step2, 1);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
    m_apply = bb->addButton(tr("3. Aplicar traducción"), QDialogButtonBox::AcceptRole);
    m_apply->setEnabled(false);
    lay->addWidget(bb);

    connect(copyBtn, &QPushButton::clicked, this, &AiTranslateDialog::copyPrompt);
    connect(pasteBtn, &QPushButton::clicked, this, [this]() {
        m_answer->setPlainText(QApplication::clipboard()->text());
    });
    connect(m_answer, &QPlainTextEdit::textChanged, this, &AiTranslateDialog::reparse);
    connect(m_rAll, &QRadioButton::toggled, this, &AiTranslateDialog::reparse);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    reparse();
}

const QList<TranslationItem> &AiTranslateDialog::selected() const
{
    return m_rMissing->isChecked() ? m_missing : m_all;
}

void AiTranslateDialog::copyPrompt()
{
    QApplication::clipboard()->setText(TranslationText::buildPrompt(selected(), m_src, m_dst));
    m_copied->setText(tr("✓ Copiado (%1 frases). Pegalo en la IA y copiá su respuesta.").arg(selected().size()));
}

void AiTranslateDialog::reparse()
{
    const QMap<int, QString> parsed = TranslationText::parseNumbered(m_answer->toPlainText());
    m_results.clear();
    QStringList missing;
    for (const TranslationItem &it : selected()) {
        if (parsed.contains(it.number))
            m_results.insert(it.number, parsed.value(it.number));
        else
            missing << QString::number(it.number);
    }
    if (m_answer->toPlainText().trimmed().isEmpty()) {
        m_status->setText(QString());
    } else if (m_results.isEmpty()) {
        m_status->setText(tr("<span style='color:#d94a4a'>No reconozco ninguna frase. La respuesta tiene que "
                             "tener las líneas numeradas como [1], [2]…</span>"));
    } else if (missing.isEmpty()) {
        m_status->setText(tr("<span style='color:#2e9e5b'>✓ Reconocidas las %1 frases.</span>").arg(m_results.size()));
    } else {
        m_status->setText(tr("<span style='color:#e08a1e'>Reconocidas %1 de %2. Faltan: %3 "
                             "(se aplican las que están).</span>")
                              .arg(m_results.size())
                              .arg(selected().size())
                              .arg(missing.mid(0, 15).join(QStringLiteral(", "))));
    }
    m_apply->setEnabled(!m_results.isEmpty());
}

// ==========================================================================
//  Configuración del traductor
// ==========================================================================

TranslatorSettingsDialog::TranslatorSettingsDialog(const TranslatorConfig &cfg, const QString &srcLang,
                                                   const QString &dstLang, QWidget *parent)
    : QDialog(parent)
    , m_src(srcLang)
    , m_dst(dstLang)
{
    setWindowTitle(tr("Configurar traductor"));
    resize(560, 380);
    auto *lay = new QVBoxLayout(this);

    m_provider = new QComboBox();
    m_provider->addItem(tr("IA externa: copiar y pegar (recomendado, no requiere configuración)"),
                        QStringLiteral("manual"));
    m_provider->addItem(tr("DeepL (traducción automática, necesita clave de API)"), QStringLiteral("deepl"));
    m_provider->addItem(tr("IA por API compatible con OpenAI (Ollama local, LM Studio, OpenAI, OpenRouter…)"),
                        QStringLiteral("llm"));
    m_provider->setCurrentIndex(std::max(0, m_provider->findData(cfg.provider)));
    lay->addWidget(m_provider);

    m_pages = new QStackedWidget();
    // manual
    auto *pManual = new QLabel(tr("Desde el menú <b>Traducción → Traducir con IA externa</b> se copia el guion "
                                  "con las instrucciones listas para pegar en Claude, ChatGPT o la IA que uses. "
                                  "Es la opción de mejor calidad y no requiere claves."));
    pManual->setWordWrap(true);
    pManual->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_pages->addWidget(pManual);
    // deepl
    auto *pDeepl = new QWidget();
    auto *fd = new QFormLayout(pDeepl);
    m_deeplKey = new QLineEdit(cfg.deeplKey);
    m_deeplKey->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    m_deeplKey->setPlaceholderText(tr("xxxxxxxx-xxxx-…:fx"));
    fd->addRow(tr("Clave de API:"), m_deeplKey);
    auto *dl = new QLabel(tr("La clave gratuita (termina en «:fx») se obtiene en "
                             "<a href='https://www.deepl.com/pro-api'>deepl.com/pro-api</a>."));
    dl->setOpenExternalLinks(true);
    dl->setWordWrap(true);
    fd->addRow(QString(), dl);
    m_pages->addWidget(pDeepl);
    // llm
    auto *pLlm = new QWidget();
    auto *fl = new QFormLayout(pLlm);
    m_preset = new QComboBox();
    m_preset->addItem(tr("Ollama (local, sin Internet)"), QStringLiteral("http://localhost:11434/v1"));
    m_preset->addItem(tr("LM Studio (local, sin Internet)"), QStringLiteral("http://localhost:1234/v1"));
    m_preset->addItem(tr("OpenAI"), QStringLiteral("https://api.openai.com/v1"));
    m_preset->addItem(tr("OpenRouter"), QStringLiteral("https://openrouter.ai/api/v1"));
    m_preset->addItem(tr("Personalizado"), QString());
    m_llmUrl = new QLineEdit(cfg.llmUrl);
    m_llmKey = new QLineEdit(cfg.llmKey);
    m_llmKey->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    m_llmKey->setPlaceholderText(tr("(vacío para Ollama / LM Studio)"));
    m_llmModel = new QLineEdit(cfg.llmModel);
    m_llmModel->setPlaceholderText(tr("nombre del modelo (en Ollama: el que muestra «ollama list»)"));
    fl->addRow(tr("Servicio:"), m_preset);
    fl->addRow(tr("URL base:"), m_llmUrl);
    fl->addRow(tr("Clave:"), m_llmKey);
    fl->addRow(tr("Modelo:"), m_llmModel);
    const int pi = m_preset->findData(cfg.llmUrl);
    m_preset->setCurrentIndex(pi >= 0 ? pi : m_preset->count() - 1);
    m_pages->addWidget(pLlm);
    lay->addWidget(m_pages, 1);

    m_auto = new QCheckBox(tr("Traducir automáticamente cada frase al agregarla o editarla"));
    m_auto->setChecked(cfg.autoTranslate);
    lay->addWidget(m_auto);

    auto *testRow = new QHBoxLayout();
    m_testBtn = new QPushButton(tr("Probar traducción"));
    m_testBtn->setAutoDefault(false);
    m_testResult = new QLabel();
    m_testResult->setWordWrap(true);
    testRow->addWidget(m_testBtn);
    testRow->addWidget(m_testResult, 1);
    lay->addLayout(testRow);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);

    m_tester = new Translator(this);
    connect(m_tester, &Translator::finished, this, [this](const QMap<int, QString> &r, const QString &err) {
        m_testBtn->setEnabled(true);
        if (!r.isEmpty())
            m_testResult->setText(tr("<span style='color:#2e9e5b'>✓ «%1»</span>").arg(r.first().toHtmlEscaped()));
        else
            m_testResult->setText(QStringLiteral("<span style='color:#d94a4a'>%1</span>").arg(err.toHtmlEscaped()));
    });

    connect(m_provider, &QComboBox::currentIndexChanged, this, &TranslatorSettingsDialog::updatePage);
    connect(m_preset, &QComboBox::currentIndexChanged, this, [this]() {
        const QString url = m_preset->currentData().toString();
        if (!url.isEmpty())
            m_llmUrl->setText(url);
    });
    connect(m_testBtn, &QPushButton::clicked, this, &TranslatorSettingsDialog::test);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    updatePage();
}

void TranslatorSettingsDialog::updatePage()
{
    m_pages->setCurrentIndex(m_provider->currentIndex());
    const bool automatic = m_provider->currentData().toString() != QLatin1String("manual");
    m_auto->setEnabled(automatic);
    m_testBtn->setEnabled(automatic);
    m_testResult->clear();
}

void TranslatorSettingsDialog::test()
{
    m_testBtn->setEnabled(false);
    m_testResult->setText(tr("Traduciendo…"));
    TranslationItem it;
    it.number = 1;
    it.text = tr("Abrimos el gestor de archivos ROX-Filer2 desde el panel de Luvarek.");
    m_tester->translate(config(), {it}, m_src, m_dst);
}

TranslatorConfig TranslatorSettingsDialog::config() const
{
    TranslatorConfig c;
    c.provider = m_provider->currentData().toString();
    c.deeplKey = m_deeplKey->text().trimmed();
    c.llmUrl = m_llmUrl->text().trimmed();
    c.llmKey = m_llmKey->text().trimmed();
    c.llmModel = m_llmModel->text().trimmed();
    c.autoTranslate = m_auto->isChecked();
    return c;
}
