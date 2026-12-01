// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — diálogo de opciones de exportación
#pragma once

#include "Renderer.h"

#include <QDialog>

class QComboBox;
class QSpinBox;
class QCheckBox;
class QLineEdit;
class QLabel;

class ExportDialog : public QDialog {
    Q_OBJECT

public:
    // warnings: líneas de advertencia a mostrar (solapamientos, etc.)
    // voiceSummary: "Inglés · Edge · en-US-AndrewMultilingualNeural"
    // srcLangName / trLangName: idiomas disponibles para subtítulos (trLangName vacío = sin traducción)
    ExportDialog(const QString &videoPath, const QString &videoCodec, bool videoHasAudio,
                 const QStringList &warnings, const QString &voiceSummary, const QString &narrLang,
                 const QString &srcLangName, const QString &trLangName, QWidget *parent = nullptr);

    ExportOptions options() const;

    static QString defaultOutputPath(const QString &videoPath, const QString &videoCodec, const QString &narrLang);

    void accept() override;

private:
    void browse();
    void updateState();

    QString m_videoPath;
    QString m_videoCodec;
    bool m_hasAudio;

    QLineEdit *m_out;
    QComboBox *m_mode;
    QSpinBox *m_origVol;
    QSpinBox *m_narrVol;
    QComboBox *m_subs;
    QLabel *m_codecNote;
    QString m_subsKey;
};
