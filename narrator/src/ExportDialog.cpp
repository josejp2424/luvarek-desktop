// SPDX-License-Identifier: GPL-3.0-or-later
#include "ExportDialog.h"
#include "MediaTools.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

ExportDialog::ExportDialog(const QString &videoPath, const QString &videoCodec, bool videoHasAudio,
                           const QStringList &warnings, const QString &voiceSummary, const QString &narrLang,
                           const QString &srcLangName, const QString &trLangName, QWidget *parent)
    : QDialog(parent)
    , m_videoPath(videoPath)
    , m_videoCodec(videoCodec)
    , m_hasAudio(videoHasAudio)
{
    setWindowTitle(tr("Exportar video narrado"));
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));

    auto *lay = new QVBoxLayout(this);
    auto *form = new QFormLayout();

    auto *outRow = new QHBoxLayout();
    m_out = new QLineEdit(defaultOutputPath(videoPath, videoCodec, narrLang));
    m_out->setMinimumWidth(420);
    auto *browseBtn = new QToolButton();
    browseBtn->setText(QStringLiteral("…"));
    outRow->addWidget(m_out, 1);
    outRow->addWidget(browseBtn);
    form->addRow(tr("Archivo de salida:"), outRow);
    auto *voiceLbl = new QLabel(QStringLiteral("<b>%1</b>").arg(voiceSummary.toHtmlEscaped()));
    form->addRow(tr("Voz:"), voiceLbl);

    m_codecNote = new QLabel();
    m_codecNote->setWordWrap(true);
    form->addRow(QString(), m_codecNote);

    m_mode = new QComboBox();
    m_mode->addItem(tr("Bajar el audio original mientras habla la voz (ducking)"), ExportOptions::Duck);
    m_mode->addItem(tr("Mezclar con el audio original (volumen fijo)"), ExportOptions::Mix);
    m_mode->addItem(tr("Reemplazar el audio original por la narración"), ExportOptions::Replace);
    const int savedMode = st.value(QStringLiteral("export/mode"), ExportOptions::Duck).toInt();
    m_mode->setCurrentIndex(std::max(0, m_mode->findData(savedMode)));
    form->addRow(tr("Audio original:"), m_mode);
    if (!videoHasAudio) {
        m_mode->setCurrentIndex(m_mode->findData(ExportOptions::Replace));
        m_mode->setEnabled(false);
        m_mode->setToolTip(tr("El video no tiene pista de audio."));
    }

    m_origVol = new QSpinBox();
    m_origVol->setRange(0, 200);
    m_origVol->setSuffix(QStringLiteral(" %"));
    m_origVol->setValue(st.value(QStringLiteral("export/origVol"), 70).toInt());
    form->addRow(tr("Volumen original:"), m_origVol);

    m_narrVol = new QSpinBox();
    m_narrVol->setRange(10, 300);
    m_narrVol->setSuffix(QStringLiteral(" %"));
    m_narrVol->setValue(st.value(QStringLiteral("export/narrVol"), 100).toInt());
    form->addRow(tr("Volumen narración:"), m_narrVol);

    m_subs = new QComboBox();
    m_subs->addItem(tr("Sin subtítulos"), 0);
    m_subs->addItem(srcLangName, 1);
    if (!trLangName.isEmpty()) {
        m_subs->addItem(trLangName, 2);
        m_subs->addItem(tr("%1 + %2 (dos pistas, elegibles en el reproductor)").arg(srcLangName, trLangName), 3);
    }
    m_subs->setToolTip(tr("Pistas de subtítulos dentro del archivo: se pueden activar o desactivar en el "
                          "reproductor o en YouTube. No se recomprime el video."));
    // Si la voz es una traducción, lo natural es mostrar subtítulos en el idioma del guion.
    // Se recuerda la elección por separado para cada idioma de voz.
    const bool voiceIsTranslation = !trLangName.isEmpty() && voiceSummary.startsWith(trLangName);
    m_subsKey = QStringLiteral("export/subtitleMode/") + narrLang;
    const int savedSubs = st.value(m_subsKey, voiceIsTranslation ? 1 : 0).toInt();
    m_subs->setCurrentIndex(std::max(0, m_subs->findData(savedSubs)));
    form->addRow(tr("Subtítulos:"), m_subs);

    lay->addLayout(form);

    if (!warnings.isEmpty()) {
        auto *warn = new QLabel(QStringLiteral("<b>%1</b><ul><li>%2</li></ul>")
                                    .arg(tr("Revisá antes de exportar:"),
                                         warnings.mid(0, 8).join(QStringLiteral("</li><li>"))));
        warn->setWordWrap(true);
        warn->setStyleSheet(QStringLiteral("QLabel{background:rgba(224,138,30,40);border-radius:4px;padding:6px;}"));
        lay->addWidget(warn);
    }

    auto *info = new QLabel(tr("El video se copia tal cual (-c:v copy): no se pierde calidad y tarda segundos."));
    info->setWordWrap(true);
    info->setEnabled(false);
    lay->addWidget(info);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Ok)->setText(tr("Exportar"));
    lay->addWidget(bb);

    connect(bb, &QDialogButtonBox::accepted, this, &ExportDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browseBtn, &QToolButton::clicked, this, &ExportDialog::browse);
    connect(m_mode, &QComboBox::currentIndexChanged, this, &ExportDialog::updateState);
    connect(m_out, &QLineEdit::textChanged, this, &ExportDialog::updateState);
    updateState();
}

QString ExportDialog::defaultOutputPath(const QString &videoPath, const QString &videoCodec, const QString &narrLang)
{
    const QFileInfo fi(videoPath);
    const QString ext = MediaTools::videoCodecFitsMp4(videoCodec) ? QStringLiteral("mp4") : QStringLiteral("mkv");
    return fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral("-narrado-") + narrLang
           + QLatin1Char('.') + ext;
}

void ExportDialog::browse()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Guardar video narrado"), m_out->text(),
                                                      tr("Video MP4 (*.mp4);;Video Matroska (*.mkv)"));
    if (!path.isEmpty())
        m_out->setText(path);
}

void ExportDialog::updateState()
{
    const int mode = m_mode->currentData().toInt();
    m_origVol->setEnabled(m_hasAudio && mode != ExportOptions::Replace);

    const QString ext = QFileInfo(m_out->text()).suffix().toLower();
    QString note;
    if (ext == QLatin1String("mp4") && !MediaTools::videoCodecFitsMp4(m_videoCodec))
        note = tr("⚠ El códec «%1» puede no entrar en MP4 sin recomprimir. Usá .mkv.").arg(m_videoCodec);
    else if (ext != QLatin1String("mp4") && ext != QLatin1String("mkv") && ext != QLatin1String("mov"))
        note = tr("⚠ Usá extensión .mp4 o .mkv.");
    else
        note = tr("Códec de video: %1 (se copia sin recomprimir)")
                   .arg(m_videoCodec.isEmpty() ? tr("desconocido") : m_videoCodec);
    m_codecNote->setText(note);
}

void ExportDialog::accept()
{
    const QString path = m_out->text().trimmed();
    const QString ext = QFileInfo(path).suffix().toLower();
    if (path.isEmpty() || (ext != QLatin1String("mp4") && ext != QLatin1String("mkv") && ext != QLatin1String("mov"))) {
        QMessageBox::warning(this, windowTitle(), tr("Elegí un archivo de salida .mp4 o .mkv."));
        return;
    }
    if (QFileInfo(path).absoluteFilePath() == QFileInfo(m_videoPath).absoluteFilePath()) {
        QMessageBox::warning(this, windowTitle(), tr("La salida no puede sobrescribir el video original."));
        return;
    }
    if (!QFileInfo(QFileInfo(path).absolutePath()).isWritable()) {
        QMessageBox::warning(this, windowTitle(), tr("No tenés permiso de escritura en esa carpeta."));
        return;
    }
    if (QFileInfo::exists(path)
        && QMessageBox::question(this, windowTitle(), tr("El archivo ya existe. ¿Reemplazarlo?"))
               != QMessageBox::Yes)
        return;

    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    st.setValue(QStringLiteral("export/mode"), m_mode->currentData().toInt());
    st.setValue(QStringLiteral("export/origVol"), m_origVol->value());
    st.setValue(QStringLiteral("export/narrVol"), m_narrVol->value());
    st.setValue(m_subsKey, m_subs->currentData().toInt());
    QDialog::accept();
}

ExportOptions ExportDialog::options() const
{
    ExportOptions o;
    o.outputPath = m_out->text().trimmed();
    o.audioMode = static_cast<ExportOptions::AudioMode>(m_mode->currentData().toInt());
    o.originalVolumePct = m_origVol->value();
    o.narrationVolumePct = m_narrVol->value();
    o.subtitleMode = m_subs->currentData().toInt();
    return o;
}
