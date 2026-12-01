// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — diálogos de traducción
#pragma once

#include "Translator.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QStackedWidget;

// Traducción con una IA externa: copiar instrucciones + guion, pegar la respuesta.
class AiTranslateDialog : public QDialog {
    Q_OBJECT

public:
    AiTranslateDialog(const QList<TranslationItem> &all, const QList<TranslationItem> &missing,
                      const QString &srcLang, const QString &dstLang, QWidget *parent = nullptr);

    // número de frase → traducción (sólo las del conjunto elegido)
    QMap<int, QString> results() const { return m_results; }

private:
    const QList<TranslationItem> &selected() const;
    void copyPrompt();
    void reparse();

    QList<TranslationItem> m_all;
    QList<TranslationItem> m_missing;
    QString m_src;
    QString m_dst;
    QMap<int, QString> m_results;

    QRadioButton *m_rAll = nullptr;
    QRadioButton *m_rMissing = nullptr;
    QLabel *m_copied = nullptr;
    QPlainTextEdit *m_answer = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_apply = nullptr;
};

// Configuración del traductor automático.
class TranslatorSettingsDialog : public QDialog {
    Q_OBJECT

public:
    TranslatorSettingsDialog(const TranslatorConfig &cfg, const QString &srcLang, const QString &dstLang,
                             QWidget *parent = nullptr);
    TranslatorConfig config() const;

private:
    void updatePage();
    void test();

    QString m_src;
    QString m_dst;
    QComboBox *m_provider = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLineEdit *m_deeplKey = nullptr;
    QComboBox *m_preset = nullptr;
    QLineEdit *m_llmUrl = nullptr;
    QLineEdit *m_llmKey = nullptr;
    QLineEdit *m_llmModel = nullptr;
    QCheckBox *m_auto = nullptr;
    QPushButton *m_testBtn = nullptr;
    QLabel *m_testResult = nullptr;
    Translator *m_tester = nullptr;
};
