// SPDX-License-Identifier: GPL-3.0-or-later
#include "MainWindow.h"
#include "ExportDialog.h"
#include "TimelineWidget.h"
#include "TranslateDialogs.h"
#include "TtsService.h"

#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QScrollArea>
#include <QResizeEvent>
#include <QScreen>
#include <QFormLayout>
#include <QGuiApplication>
#include <QAudioOutput>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMediaPlayer>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoWidget>
#include <algorithm>
#include <cmath>

#ifndef LUVAREK_NARRATOR_VERSION
#define LUVAREK_NARRATOR_VERSION "0.3.4"
#endif

namespace {

constexpr int kColNum = 0;
constexpr int kColStart = 1;
constexpr int kColVoice = 2;
constexpr int kColText = 3;
constexpr int kColTr = 4;
constexpr int kMaxUndo = 200;

bool isTextEntry(QWidget *w)
{
    return qobject_cast<QLineEdit *>(w) || qobject_cast<QTextEdit *>(w) || qobject_cast<QPlainTextEdit *>(w)
           || qobject_cast<QAbstractSpinBox *>(w);
}

QString lastDir(const QString &key)
{
    return QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).value(QStringLiteral("dirs/") + key, QDir::homePath()).toString();
}

void rememberDir(const QString &key, const QString &file)
{
    QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("dirs/") + key, QFileInfo(file).absolutePath());
}

QString engineName(const QString &engine)
{
    if (engine == QLatin1String("edge"))
        return QStringLiteral("Edge TTS");
    if (engine == QLatin1String("piper"))
        return QStringLiteral("Piper");
    return QStringLiteral("eSpeak NG");
}

} // namespace

// =====================================================================
//  Construcción
// =====================================================================

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    if (parent) setWindowFlags(Qt::Widget);
    setAcceptDrops(true);
    m_tts = new TtsService(this);
    m_renderer = new Renderer(this);
    m_translator = new Translator(this);
    m_trCfg = TranslatorConfig::load();

    m_player = new QMediaPlayer(this);
    m_audioOut = new QAudioOutput(this);
    m_player->setAudioOutput(m_audioOut);

    m_narrPlayer = new QMediaPlayer(this);
    m_narrOut = new QAudioOutput(this);
    m_narrPlayer->setAudioOutput(m_narrOut);

    m_tick = new QTimer(this);
    m_tick->setInterval(40);

    buildUi();
    buildMenus();
    loadSettings();

    m_player->setVideoOutput(m_videoWidget);

    // --- reproductor ---
    connect(m_tick, &QTimer::timeout, this, &MainWindow::onTick);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState st) {
        const bool playing = (st == QMediaPlayer::PlayingState);
        m_btnPlay->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
        if (playing) {
            m_tick->start();
        } else {
            m_tick->stop();
            onTick();
        }
        syncNarration(true);
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 d) {
        if (m_videoInfo.durationMs <= 0 && d > 0) {
            m_timeline->setDuration(d);
            refreshAll();
        }
        onTick();
    });
    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64) {
        if (!m_tick->isActive())
            onTick();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString &msg) {
        if (e != QMediaPlayer::NoError)
            status(tr("Error del reproductor: %1").arg(msg), 10000);
    });

    connect(m_narrPlayer, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        if ((s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) && m_narrPendingSeek) {
            m_narrPendingSeek = false;
            if (!m_previewPlaying) {
                const qint64 off = static_cast<qint64>((m_player->position() - m_narrStartMs) * m_narrTempo);
                if (off > 50)
                    m_narrPlayer->setPosition(off);
            }
        }
        if (s == QMediaPlayer::EndOfMedia && m_previewPlaying) {
            m_previewPlaying = false;
            m_btnPreview->setText(tr("Probar voz"));
        }
    });

    // --- voz ---
    connect(m_tts, &TtsService::clipReady, this, [this](const QString &key, qint64) {
        refreshAll();
        if (key == m_previewKey) {
            m_previewKey.clear();
            playClip(m_previewPath);
        }
    });
    connect(m_tts, &TtsService::clipFailed, this, [this](const QString &key, const QString &err) {
        if (key == m_previewKey) {
            m_previewKey.clear();
            QMessageBox::warning(this, tr("No se pudo generar la voz"), err);
        }
        status(tr("Error de voz: %1").arg(err.section(QLatin1Char('\n'), -1)), 10000);
        refreshAll();
    });
    connect(m_tts, &TtsService::queueProgress, this, [this](int done, int total) {
        m_genBar->setVisible(total > 0);
        m_genCancel->setVisible(total > 0);
        m_genBar->setRange(0, std::max(1, total));
        m_genBar->setValue(done);
        m_genBar->setFormat(tr("Voces %1/%2").arg(done).arg(total));
        if (m_exportStage == ExportStage::Synth && m_progress) {
            m_progress->setMaximum(std::max(1, total));
            m_progress->setValue(done);
            m_progress->setLabelText(tr("Generando voces… %1 de %2").arg(done).arg(total));
        }
    });
    connect(m_tts, &TtsService::chunkProgress, this, [this](int current, int total, int attempt) {
        const QString detail = tr("Bloque de voz %1/%2 (intento %3/3)").arg(current).arg(total).arg(attempt);
        m_genBar->setFormat(detail);
        if (m_exportStage == ExportStage::Synth && m_progress)
            m_progress->setLabelText(detail);
        status(detail, 12000);
    });
    connect(m_tts, &TtsService::queueFinished, this, [this](int failures, const QString &lastError) {
        m_genBar->hide();
        m_genCancel->hide();
        refreshAll();
        if (m_exportStage == ExportStage::Synth) {
            if (failures < 0) {
                finishExportUi();
                status(tr("Exportación cancelada."));
            } else if (failures > 0) {
                finishExportUi();
                QMessageBox::critical(this, tr("Error al generar voces"),
                                      tr("No se pudieron generar %1 voces.\n\nÚltimo error:\n%2")
                                          .arg(failures)
                                          .arg(lastError));
            } else {
                startRender();
            }
            return;
        }
        if (failures > 0)
            status(tr("%n voz/voces no se pudieron generar: %1", nullptr, failures)
                       .arg(lastError.section(QLatin1Char('\n'), -1)),
                   15000);
        else if (failures == 0)
            status(tr("Voces generadas."));
    });
    connect(m_tts, &TtsService::edgeVoicesFetched, this, [this](const QStringList &voices, const QString &err) {
        m_voiceTool->setEnabled(true);
        if (voices.isEmpty()) {
            QMessageBox::warning(this, tr("Voces de Edge"), tr("No se pudo obtener la lista de voces.\n\n%1").arg(err));
            return;
        }
        m_edgeVoices = voices;
        QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("tts/edgeVoices"), voices);
        const QString cur = m_voice->currentText();
        fillVoices();
        m_voice->setCurrentText(cur);
        int n = 0;
        for (const QString &v : voices)
            if (TtsService::edgeVoiceMatches(v, m_narrLang))
                ++n;
        status(tr("%1 voces de Edge en %2 (%3 en total).").arg(n).arg(Lang::name(m_narrLang)).arg(voices.size()));
    });

    // --- traducción ---
    connect(m_translator, &Translator::finished, this, &MainWindow::onTranslated);
    connect(m_translator, &Translator::progress, this, [this](int done, int total) {
        if (m_trProgress) {
            m_trProgress->setMaximum(std::max(1, total));
            m_trProgress->setValue(done);
        }
    });

    // --- render ---
    connect(m_renderer, &Renderer::progress, this, [this](int pct, const QString &detail) {
        if (m_progress) {
            m_progress->setMaximum(100);
            m_progress->setValue(pct);
            m_progress->setLabelText(detail);
        }
    });
    connect(m_renderer, &Renderer::finished, this, [this](bool ok, const QString &msg) {
        finishExportUi();
        if (!ok) {
            if (msg.contains(tr("cancelada")))
                status(msg);
            else
                QMessageBox::critical(this, tr("Error al exportar"), msg);
            return;
        }
        status(tr("Exportado: %1").arg(msg), 15000);
        QMessageBox box(QMessageBox::Information, tr("Exportación terminada"), tr("Se generó:\n%1").arg(msg),
                        QMessageBox::Close, this);
        QPushButton *openFile = box.addButton(tr("Abrir"), QMessageBox::ActionRole);
        QPushButton *openDir = box.addButton(tr("Abrir carpeta"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == openFile)
            QDesktopServices::openUrl(QUrl::fromLocalFile(msg));
        else if (box.clickedButton() == openDir)
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(msg).absolutePath()));
    });

    qApp->installEventFilter(this);
    newSegmentMode();
    refreshAll();
    updateTitle();

    if (!MediaTools::findExecutable({QStringLiteral("ffmpeg")}).isEmpty()
        && !MediaTools::findExecutable({QStringLiteral("ffprobe")}).isEmpty())
        status(tr("Listo. Abrí un video (Ctrl+O) o arrastralo a la ventana."));
    else
        status(tr("⚠ Falta ffmpeg/ffprobe: instalalo con  sudo apt install ffmpeg"), 0);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    delete m_exportTmp;
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *mainLay = new QVBoxLayout(central);
    mainLay->setContentsMargins(6, 6, 6, 4);

    m_splitter = new QSplitter(Qt::Horizontal);

    // ---------------------------------------------------- panel izquierdo
    auto *left = new QWidget();
    auto *leftLay = new QVBoxLayout(left);
    leftLay->setContentsMargins(0, 0, 4, 0);

    m_videoStack = new QStackedWidget();
    auto *placeholder = new QWidget();
    auto *phLay = new QVBoxLayout(placeholder);
    auto *phLabel = new QLabel(tr("<h3>Arrastrá un video acá</h3><p>o abrilo con <b>Ctrl+O</b></p>"
                                  "<p style='color:gray'>mp4 · mkv · webm · avi · mov</p>"));
    phLabel->setAlignment(Qt::AlignCenter);
    auto *phBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Abrir video…"));
    phBtn->setMaximumWidth(220);
    phLay->addStretch();
    phLay->addWidget(phLabel);
    phLay->addWidget(phBtn, 0, Qt::AlignHCenter);
    phLay->addStretch();
    placeholder->setAutoFillBackground(true);
    placeholder->setBackgroundRole(QPalette::Base);
    connect(phBtn, &QPushButton::clicked, this, &MainWindow::openVideoDialog);

    m_videoWidget = new QVideoWidget();
    m_videoWidget->setMinimumSize(160, 90);
    m_videoWidget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_videoStack->addWidget(placeholder);
    m_videoStack->addWidget(m_videoWidget);
    leftLay->addWidget(m_videoStack, 1);

    m_timeline = new TimelineWidget();
    // Timeline is below both preview and voice controls.

    auto *transport = new QHBoxLayout();
    auto mkTool = [this](QStyle::StandardPixmap icon, const QString &tip) {
        auto *b = new QToolButton();
        b->setIcon(style()->standardIcon(icon));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setIconSize(QSize(22, 22));
        return b;
    };
    auto *btnBack = mkTool(QStyle::SP_MediaSeekBackward, tr("Retroceder 2 s (Alt+←)"));
    m_btnPlay = mkTool(QStyle::SP_MediaPlay, tr("Reproducir / pausa (Espacio o Ctrl+Espacio)"));
    auto *btnFwd = mkTool(QStyle::SP_MediaSeekForward, tr("Avanzar 2 s (Alt+→)"));
    m_lblTime = new QLabel(QStringLiteral("00:00.0 / 00:00.0"));
    QFont mono = m_lblTime->font();
    mono.setFamily(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    m_lblTime->setFont(mono);

    auto *btnNarr = new QToolButton();
    btnNarr->setToolButtonStyle(Qt::ToolButtonIconOnly);
    btnNarr->setAutoRaise(true);

    auto *btnMark = new QPushButton(tr("Agregar texto aquí (F5)"));
    btnMark->setIcon(style()->standardIcon(QStyle::SP_DialogYesButton));
    btnMark->setStyleSheet(QStringLiteral("font-weight:bold; padding:5px 12px;"));
    btnMark->setToolTip(tr("Pausa el video y empieza una frase nueva en la posición actual"));

    transport->addWidget(btnBack);
    transport->addWidget(m_btnPlay);
    transport->addWidget(btnFwd);
    transport->addSpacing(6);
    transport->addWidget(m_lblTime);
    transport->addSpacing(10);
    transport->addWidget(btnNarr);
    transport->addStretch();
    leftLay->addLayout(transport);
    leftLay->addWidget(btnMark);

    // ---------------------------------------------------- panel derecho
    auto *right = new QWidget();
    auto *rightLay = new QVBoxLayout(right);
    rightLay->setContentsMargins(4, 0, 0, 0);

    auto *voiceBox = new QGroupBox(tr("Narración"));
    auto *vLay = new QVBoxLayout(voiceBox);
    auto *row0 = new QHBoxLayout();
    m_narrCombo = new QComboBox();
    m_narrCombo->setToolTip(tr("Idioma en el que habla la voz. Si no es el del guion, se narra la traducción."));
    vLay->addWidget(new QLabel(tr("Script language")));
    auto *scriptLanguage = new QComboBox(voiceBox);
    for (const auto &li : Lang::all()) scriptLanguage->addItem(li.name, li.code);
    scriptLanguage->setCurrentIndex(scriptLanguage->findData(m_srcLang));
    scriptLanguage->setObjectName("scriptLanguage");
    connect(scriptLanguage, &QComboBox::currentIndexChanged, this, [this, scriptLanguage] {
        const QString lang = scriptLanguage->currentData().toString();
        if (lang.isEmpty() || lang == m_srcLang) return;
        if (!m_segs.isEmpty()) {
            QSignalBlocker blocker(scriptLanguage);
            scriptLanguage->setCurrentIndex(scriptLanguage->findData(m_srcLang));
            status(tr("Change script language before adding narration segments.")); return;
        }
        const QString old = m_srcLang;
        m_srcLang = lang;
        if (m_narrLang == old) m_narrLang = lang;
        if (m_targetLang == lang) m_targetLang = lang == "en" ? "es" : "en";
        updateLangLabels();
        applyTts(ttsForLang(m_narrLang));
        refreshAll();
    });
    vLay->addWidget(scriptLanguage);
    vLay->addWidget(new QLabel(tr("Idioma de la voz:")));
    row0->addWidget(m_narrCombo, 1);
    m_narrCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_narrCombo->setMinimumContentsLength(12);
    vLay->addLayout(row0);

    auto *row1 = new QHBoxLayout();
    m_engine = new QComboBox();
    m_engine->addItem(tr("Edge TTS (online, neural)"), QStringLiteral("edge"));
    m_engine->addItem(tr("Piper (offline, neural)"), QStringLiteral("piper"));
    m_engine->addItem(tr("eSpeak NG (offline, básico)"), QStringLiteral("espeak"));
    m_voice = new QComboBox();
    m_voice->setMinimumContentsLength(12);
    m_voice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_voiceTool = new QToolButton();
    vLay->addWidget(new QLabel(tr("Motor de voz")));
    vLay->addWidget(m_engine);
    row1->addWidget(m_voice, 1);
    row1->addWidget(m_voiceTool);
    vLay->addLayout(row1);

    auto *row2 = new QHBoxLayout();
    m_rate = new QDoubleSpinBox();
    m_rate->setRange(0.70, 1.50);
    m_rate->setSingleStep(0.05);
    m_rate->setDecimals(2);
    m_rate->setValue(1.0);
    m_rate->setSuffix(QStringLiteral("x"));
    m_autoFit = new QCheckBox(tr("Acelerar frases que no entran, hasta"));
    m_autoFit->setToolTip(tr("Si una frase dura más que el espacio hasta la siguiente, se acelera sin "
                             "cambiar el tono (atempo) para que no se pisen."));
    m_maxTempo = new QDoubleSpinBox();
    m_maxTempo->setRange(1.05, 2.0);
    m_maxTempo->setSingleStep(0.05);
    m_maxTempo->setValue(1.25);
    m_maxTempo->setSuffix(QStringLiteral("x"));
    row2->addWidget(new QLabel(tr("Velocidad:")));
    row2->addWidget(m_rate);
    row2->addStretch();
    vLay->addLayout(row2);
    auto *fitRow = new QHBoxLayout;
    fitRow->addWidget(m_autoFit, 1);
    fitRow->addWidget(m_maxTempo);
    vLay->addLayout(fitRow);

    m_hint = new QLabel();
    m_hint->setWordWrap(true);
    m_hint->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_hint->setOpenExternalLinks(true);
    m_hint->setStyleSheet(QStringLiteral("QLabel{background:rgba(217,74,74,35);border-radius:4px;padding:4px;}"));
    m_hint->hide();
    vLay->addWidget(m_hint);
    auto *testVoice = new QPushButton(style()->standardIcon(QStyle::SP_MediaVolume), tr("Probar voz"));
    vLay->addWidget(testVoice);
    connect(testVoice, &QPushButton::clicked, this, &MainWindow::previewEditorVoice);
    rightLay->addWidget(voiceBox);

    m_table = new QTableWidget(0, 5);
    m_table->horizontalHeader()->setSectionResizeMode(kColNum, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColStart, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColVoice, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColText, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(kColTr, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setTextElideMode(Qt::ElideRight);
    auto *scriptBox = new QGroupBox(tr("Script and translation"));
    auto *scriptLayout = new QVBoxLayout(scriptBox);
    m_table->setMinimumHeight(95);
    scriptLayout->addWidget(m_table, 1);

    auto *editBox = new QGroupBox();
    auto *eLay = new QVBoxLayout(editBox);
    auto *eTop = new QHBoxLayout();
    m_editLabel = new QLabel();
    m_editLabel->setStyleSheet(QStringLiteral("font-weight:bold;"));
    auto *btnMinus = new QToolButton();
    btnMinus->setText(QStringLiteral("−0.1 s"));
    btnMinus->setToolTip(tr("Adelantar el inicio 100 ms (Ctrl+[)"));
    auto *btnPlus = new QToolButton();
    btnPlus->setText(QStringLiteral("+0.1 s"));
    btnPlus->setToolTip(tr("Atrasar el inicio 100 ms (Ctrl+])"));
    auto *btnHere = new QToolButton();
    btnHere->setText(tr("Inicio = posición (F6)"));
    btnHere->setToolTip(tr("Mueve el inicio de la frase seleccionada a la posición actual del video"));
    auto *btnNew = new QToolButton();
    btnNew->setText(tr("+ Nuevo texto (Esc)"));
    btnNew->setToolTip(tr("Deja de editar y vuelve a escribir una frase nueva"));
    eTop->addWidget(m_editLabel, 1);
    eTop->addWidget(btnMinus);
    eTop->addWidget(btnPlus);
    eTop->addWidget(btnHere);
    eTop->addWidget(btnNew);
    eLay->addLayout(eTop);
    auto *timeRow = new QHBoxLayout;
    timeRow->addWidget(new QLabel(tr("Tiempo de inicio")));
    m_startEdit = new QLineEdit;
    m_startEdit->setMaximumWidth(130);
    m_startEdit->setPlaceholderText(QStringLiteral("00:00.0"));
    timeRow->addWidget(m_startEdit);
    auto *applyStart = new QPushButton(tr("Aplicar tiempo"));
    timeRow->addWidget(applyStart);
    timeRow->addStretch();
    eLay->addLayout(timeRow);
    connect(applyStart, &QPushButton::clicked, this, &MainWindow::applyStartTime);
    connect(m_startEdit, &QLineEdit::returnPressed, this, &MainWindow::applyStartTime);

    auto *grid = new QGridLayout();
    m_srcLabel = new QLabel();
    m_trLabel = new QLabel();
    m_editor = new QPlainTextEdit();
    m_editor->setPlaceholderText(tr("Escribí lo que se va a decir en este punto del video…"));
    m_editor->setMaximumHeight(74);
    m_editor->setTabChangesFocus(true);
    m_editor->installEventFilter(this);
    m_trEditor = new QPlainTextEdit();
    m_trEditor->setMaximumHeight(74);
    m_trEditor->setTabChangesFocus(true);
    m_trEditor->installEventFilter(this);
    m_btnTranslateOne = new QToolButton();
    m_btnTranslateOne->setText(tr("Traducir"));
    m_btnTranslateOne->setToolTip(tr("Traducir el texto de arriba con el traductor automático (Ctrl+T)"));
    grid->addWidget(m_srcLabel, 0, 0, Qt::AlignTop);
    grid->addWidget(m_editor, 0, 1);
    grid->addWidget(m_trLabel, 1, 0, Qt::AlignTop);
    grid->addWidget(m_trEditor, 1, 1);
    grid->addWidget(m_btnTranslateOne, 1, 2, Qt::AlignTop);
    grid->setColumnStretch(1, 1);
    eLay->addLayout(grid);

    auto *eBtns = new QHBoxLayout();
    m_btnPreview = new QPushButton(style()->standardIcon(QStyle::SP_MediaVolume), tr("Probar voz"));
    m_btnPreview->setToolTip(tr("Genera y escucha la frase en el idioma de la voz (Ctrl+P)"));
    auto *btnDel = new QPushButton(style()->standardIcon(QStyle::SP_TrashIcon), tr("Borrar"));
    btnDel->setToolTip(tr("Borra la frase seleccionada (Supr en la tabla)"));
    m_btnCommit = new QPushButton();
    m_btnCommit->setStyleSheet(QStringLiteral("font-weight:bold; padding:5px 12px;"));
    eBtns->addWidget(m_btnPreview);
    eBtns->addWidget(btnDel);
    eBtns->addStretch();
    eBtns->addWidget(m_btnCommit);
    auto *nextText = new QPushButton(tr("Guardar y agregar otro texto"));
    connect(nextText, &QPushButton::clicked, this, &MainWindow::captureNew);
    eLay->addLayout(eBtns);
    eLay->addWidget(nextText);
    scriptLayout->addWidget(editBox);

    auto *btnExport = new QPushButton(style()->standardIcon(QStyle::SP_DialogSaveButton),
                                      tr("Exportar video narrado…"));
    btnExport->setStyleSheet(QStringLiteral("font-weight:bold; padding:8px 16px;"));
    btnExport->setToolTip(tr("Ctrl+E"));
    auto *expRow = new QHBoxLayout();
    expRow->addStretch();
    expRow->addWidget(btnExport);
    auto *translateAll = new QPushButton(tr("Traducir"));
    auto *generateVoices = new QPushButton(tr("Generar todas las voces"));
    connect(translateAll, &QPushButton::clicked, this, &MainWindow::translateMissing);
    connect(generateVoices, &QPushButton::clicked, this, &MainWindow::generateAll);
    expRow->insertWidget(0, translateAll);
    expRow->insertWidget(1, generateVoices);
    scriptLayout->addLayout(expRow);

    m_splitter->addWidget(left);
    m_splitter->addWidget(right);
    m_splitter->setStretchFactor(0, 3);
    m_splitter->setStretchFactor(1, 2);
    m_splitter->setChildrenCollapsible(false);
    mainLay->addWidget(m_splitter, 3);
    auto *timelineBox = new QGroupBox(tr("Timeline"));
    auto *timelineLayout = new QVBoxLayout(timelineBox);
    auto *zoomRow = new QHBoxLayout;
    zoomRow->addStretch();
    auto *zoomOut = new QToolButton; zoomOut->setText("−"); zoomOut->setToolTip(tr("Zoom out"));
    auto *zoomIn = new QToolButton; zoomIn->setText("+"); zoomIn->setToolTip(tr("Zoom in"));
    auto *zoomFit = new QToolButton; zoomFit->setText(tr("Fit"));
    zoomRow->addWidget(zoomOut); zoomRow->addWidget(zoomIn); zoomRow->addWidget(zoomFit);
    connect(zoomOut, &QToolButton::clicked, m_timeline, [this]{m_timeline->zoomBy(0.8);});
    connect(zoomIn, &QToolButton::clicked, m_timeline, [this]{m_timeline->zoomBy(1.25);});
    connect(zoomFit, &QToolButton::clicked, m_timeline, &TimelineWidget::zoomToFit);
    timelineLayout->addLayout(zoomRow);
    timelineLayout->addWidget(m_timeline);
    mainLay->addWidget(timelineBox);
    mainLay->addWidget(scriptBox, 2);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(central);
    setCentralWidget(scroll);

    // --- barra de estado ---
    m_summary = new QLabel();
    m_genBar = new QProgressBar();
    m_genBar->setMaximumWidth(170);
    m_genBar->setTextVisible(true);
    m_genBar->hide();
    m_genCancel = new QToolButton();
    m_genCancel->setIcon(style()->standardIcon(QStyle::SP_DialogCancelButton));
    m_genCancel->setToolTip(tr("Cancelar generación de voces"));
    m_genCancel->setAutoRaise(true);
    m_genCancel->hide();
    statusBar()->addPermanentWidget(m_summary);
    statusBar()->addPermanentWidget(m_genBar);
    statusBar()->addPermanentWidget(m_genCancel);

    // --- conexiones de la UI ---
    connect(btnBack, &QToolButton::clicked, this, [this]() { seekRelative(-2000); });
    connect(btnFwd, &QToolButton::clicked, this, [this]() { seekRelative(2000); });
    connect(m_btnPlay, &QToolButton::clicked, this, &MainWindow::togglePlay);
    connect(btnMark, &QPushButton::clicked, this, &MainWindow::captureNew);
    connect(m_timeline, &TimelineWidget::seekRequested, this, &MainWindow::seekTo);
    connect(m_timeline, &TimelineWidget::itemClicked, this, [this](int id) { selectSegment(id, true); });
    connect(m_timeline, &TimelineWidget::itemMoved, this, &MainWindow::onTimelineMoved);

    connect(m_narrCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onNarrLangChanged);
    connect(m_engine, &QComboBox::currentIndexChanged, this, &MainWindow::onEngineChanged);
    connect(m_voice, &QComboBox::currentTextChanged, this, &MainWindow::onTtsParamsChanged);
    connect(m_rate, &QDoubleSpinBox::valueChanged, this, &MainWindow::onTtsParamsChanged);
    connect(m_autoFit, &QCheckBox::toggled, this, [this](bool on) {
        m_maxTempo->setEnabled(on);
        refreshAll();
    });
    connect(m_maxTempo, &QDoubleSpinBox::valueChanged, this, &MainWindow::refreshAll);
    connect(m_voiceTool, &QToolButton::clicked, this, &MainWindow::onVoiceToolClicked);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &MainWindow::onTableSelectionChanged);
    connect(m_table, &QTableWidget::itemChanged, this, &MainWindow::onTableItemChanged);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int col) {
        if (col == kColTr)
            m_trEditor->setFocus();
        else if (col != kColStart)
            m_editor->setFocus();
    });
    auto *delAct = new QAction(this);
    delAct->setShortcut(QKeySequence::Delete);
    delAct->setShortcutContext(Qt::WidgetShortcut);
    connect(delAct, &QAction::triggered, this, &MainWindow::deleteSelected);
    m_table->addAction(delAct);

    connect(btnMinus, &QToolButton::clicked, this, [this]() { nudgeSelected(-100); });
    connect(btnPlus, &QToolButton::clicked, this, [this]() { nudgeSelected(100); });
    connect(btnHere, &QToolButton::clicked, this, &MainWindow::setSelectedStartToPlayhead);
    connect(btnNew, &QToolButton::clicked, this, &MainWindow::captureNew);
    connect(m_btnTranslateOne, &QToolButton::clicked, this, &MainWindow::translateCurrent);
    connect(m_btnPreview, &QPushButton::clicked, this, &MainWindow::previewEditorVoice);
    connect(btnDel, &QPushButton::clicked, this, &MainWindow::deleteSelected);
    connect(m_btnCommit, &QPushButton::clicked, this, &MainWindow::commitEditor);
    connect(btnExport, &QPushButton::clicked, this, &MainWindow::exportVideo);
    connect(m_genCancel, &QToolButton::clicked, m_tts, &TtsService::cancelAll);

    // El botón de narración usa la acción (se crea en buildMenus)
    QTimer::singleShot(0, this, [this, btnNarr]() { btnNarr->setDefaultAction(m_actNarr); });
}

void MainWindow::buildMenus()
{
    menuBar()->setNativeMenuBar(false);
    auto add = [this](QMenu *menu, const QString &text, const QKeySequence &ks, auto slot) {
        QAction *a = menu->addAction(text);
        if (!ks.isEmpty())
            a->setShortcut(ks);
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        connect(a, &QAction::triggered, this, slot);
        addAction(a); // atajo activo aunque el menú esté oculto
        return a;
    };

    QMenu *file = menuBar()->addMenu(tr("&Archivo"));
    add(file, tr("Nuevo proyecto"), QKeySequence::New, &MainWindow::newProject);
    add(file, tr("Abrir video…"), QKeySequence::Open, &MainWindow::openVideoDialog);
    add(file, tr("Abrir proyecto…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O), &MainWindow::openProjectDialog);
    file->addSeparator();
    add(file, tr("Guardar proyecto"), QKeySequence::Save, &MainWindow::saveProject);
    add(file, tr("Guardar proyecto como…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), &MainWindow::saveProjectAs);
    file->addSeparator();
    add(file, tr("Importar guion (.json / .srt)…"), QKeySequence(Qt::CTRL | Qt::Key_I), &MainWindow::importScriptDialog);
    m_actSrtSrc = add(file, QString(), QKeySequence(), [this]() { exportSrtDialog(m_srcLang); });
    m_actSrtTr = add(file, QString(), QKeySequence(), [this]() { exportSrtDialog(m_targetLang); });
    add(file, tr("Exportar sólo la pista de narración…"), QKeySequence(), &MainWindow::exportAudioOnly);
    add(file, tr("Exportar video narrado…"), QKeySequence(Qt::CTRL | Qt::Key_E), &MainWindow::exportVideo);
    file->addSeparator();
    add(file, tr("Salir"), QKeySequence::Quit, [this]{ window()->close(); });

    QMenu *edit = menuBar()->addMenu(tr("&Editar"));
    m_actUndo = add(edit, tr("Deshacer"), QKeySequence::Undo, &MainWindow::undo);
    m_actRedo = add(edit, tr("Rehacer"), QKeySequence::Redo, &MainWindow::redo);
    edit->addSeparator();
    add(edit, tr("Marcar frase nueva en la posición actual"), QKeySequence(Qt::Key_F5), &MainWindow::captureNew);
    QAction *commit = add(edit, tr("Agregar / actualizar frase"), QKeySequence(Qt::CTRL | Qt::Key_Return),
                          &MainWindow::commitEditor);
    commit->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)});
    add(edit, tr("Inicio de la frase = posición actual"), QKeySequence(Qt::Key_F6),
        &MainWindow::setSelectedStartToPlayhead);
    add(edit, tr("Adelantar inicio 0.1 s"), QKeySequence(Qt::CTRL | Qt::Key_BracketLeft),
        [this]() { nudgeSelected(-100); });
    add(edit, tr("Atrasar inicio 0.1 s"), QKeySequence(Qt::CTRL | Qt::Key_BracketRight),
        [this]() { nudgeSelected(100); });
    add(edit, tr("Frase anterior"), QKeySequence(Qt::ALT | Qt::Key_Up), [this]() { selectAdjacent(-1); });
    add(edit, tr("Frase siguiente"), QKeySequence(Qt::ALT | Qt::Key_Down), [this]() { selectAdjacent(1); });
    add(edit, tr("Borrar frase seleccionada"), QKeySequence(Qt::CTRL | Qt::Key_Delete), &MainWindow::deleteSelected);

    QMenu *play = menuBar()->addMenu(tr("&Reproducción"));
    add(play, tr("Reproducir / pausa"), QKeySequence(Qt::CTRL | Qt::Key_Space), &MainWindow::togglePlay);
    add(play, tr("Retroceder 2 s"), QKeySequence(Qt::ALT | Qt::Key_Left), [this]() { seekRelative(-2000); });
    add(play, tr("Avanzar 2 s"), QKeySequence(Qt::ALT | Qt::Key_Right), [this]() { seekRelative(2000); });
    add(play, tr("Retroceder 0.1 s"), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Left), [this]() { seekRelative(-100); });
    add(play, tr("Avanzar 0.1 s"), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Right), [this]() { seekRelative(100); });
    play->addSeparator();
    m_actNarr = add(play, tr("Escuchar narración al reproducir"), QKeySequence(Qt::CTRL | Qt::Key_L), [this]() {
        QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
        m_previewMode = st.value(QStringLiteral("export/mode"), ExportOptions::Duck).toInt();
        m_previewOrigVol = st.value(QStringLiteral("export/origVol"), 70).toInt();
        if (!m_actNarr->isChecked())
            stopNarration();
        syncNarration(true);
    });
    m_actNarr->setCheckable(true);
    m_actNarr->setIcon(style()->standardIcon(QStyle::SP_MediaVolume));
    m_actNarr->setIconText(tr("Narración"));
    m_actNarr->setToolTip(tr("Escuchar las voces generadas sincronizadas con el video (Ctrl+L)"));

    QMenu *voice = menuBar()->addMenu(tr("&Voz"));
    add(voice, tr("Probar voz del editor"), QKeySequence(Qt::CTRL | Qt::Key_P), &MainWindow::previewEditorVoice);
    add(voice, tr("Generar todas las voces"), QKeySequence(Qt::CTRL | Qt::Key_G), &MainWindow::generateAll);
    voice->addSeparator();
    m_actAutoGen = voice->addAction(tr("Generar la voz automáticamente al agregar una frase"));
    m_actAutoGen->setCheckable(true);
    m_actResume = voice->addAction(tr("Seguir reproduciendo al agregar una frase"));
    m_actResume->setCheckable(true);
    voice->addSeparator();
    add(voice, tr("Carpeta de modelos Piper…"), QKeySequence(), [this]() {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Carpeta con modelos .onnx de Piper"),
                                                              m_piperDirs.value(0, QDir::homePath()));
        if (dir.isEmpty())
            return;
        m_piperDirs.removeAll(dir);
        m_piperDirs.prepend(dir);
        QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("tts/piperDirs"), m_piperDirs);
        fillVoices();
        updateEngineHint();
        refreshAll();
    });
    add(voice, tr("Vaciar caché de voces…"), QKeySequence(), &MainWindow::clearCacheDialog);

    QMenu *trm = menuBar()->addMenu(tr("&Traducción"));
    m_targetMenu = trm->addMenu(tr("Idioma de la traducción"));
    m_targetGroup = new QActionGroup(this);
    m_targetGroup->setExclusive(true);
    for (const Lang::Info &li : Lang::all()) {
        QAction *a = m_targetMenu->addAction(li.name);
        a->setCheckable(true);
        a->setData(li.code);
        m_targetGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, code = li.code]() { setTargetLang(code); });
    }
    trm->addSeparator();
    m_actAiTranslate = add(trm, QString(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), &MainWindow::openAiTranslate);
    add(trm, tr("Traducir la frase del editor"), QKeySequence(Qt::CTRL | Qt::Key_T), &MainWindow::translateCurrent);
    m_actTranslateMissing = add(trm, QString(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T),
                                &MainWindow::translateMissing);
    trm->addSeparator();
    add(trm, tr("Configurar traductor…"), QKeySequence(), &MainWindow::openTranslatorSettings);
    m_actClearTr = add(trm, QString(), QKeySequence(), &MainWindow::clearTranslations);

    QMenu *help = menuBar()->addMenu(tr("A&yuda"));
    add(help, tr("Atajos de teclado"), QKeySequence(Qt::Key_F1), &MainWindow::showShortcuts);
    add(help, tr("Acerca de"), QKeySequence(), &MainWindow::showAbout);
}

void MainWindow::loadSettings()
{
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    if (isWindow()) restoreGeometry(st.value(QStringLiteral("ui/geometry")).toByteArray());
    if (!m_splitter->restoreState(st.value(QStringLiteral("ui/splitter")).toByteArray()))
        m_splitter->setSizes({680, 600});
    if (isWindow()) {
        if (!st.contains(QStringLiteral("ui/geometry"))) resize(1050, 730);
        if (auto *screen = QGuiApplication::primaryScreen()) {
            const QRect area = screen->availableGeometry();
            resize(size().boundedTo(area.size() - QSize(24,48)));
            move(area.center() - rect().center());
        }
    }

    m_piperDirs = st.value(QStringLiteral("tts/piperDirs")).toStringList();
    m_edgeVoices = st.value(QStringLiteral("tts/edgeVoices")).toStringList();
    m_actAutoGen->setChecked(st.value(QStringLiteral("tts/autoGen"), true).toBool());
    m_actResume->setChecked(st.value(QStringLiteral("ui/resumeOnAdd"), false).toBool());
    m_actNarr->setChecked(st.value(QStringLiteral("ui/narrPreview"), true).toBool());
    m_previewMode = st.value(QStringLiteral("export/mode"), ExportOptions::Duck).toInt();
    m_previewOrigVol = st.value(QStringLiteral("export/origVol"), 70).toInt();
    m_autoFit->setChecked(st.value(QStringLiteral("tts/autoFit"), true).toBool());
    m_maxTempo->setValue(st.value(QStringLiteral("tts/maxTempo"), 1.25).toDouble());
    m_maxTempo->setEnabled(m_autoFit->isChecked());

    m_targetLang = st.value(QStringLiteral("lang/target"), QStringLiteral("en")).toString();
    if (m_targetLang == m_srcLang)
        m_targetLang = QStringLiteral("en");
    m_narrLang = st.value(QStringLiteral("lang/narration"), m_srcLang).toString();
    if (m_narrLang != m_srcLang)
        m_targetLang = m_narrLang;
    updateLangLabels();
    applyTts(ttsForLang(m_narrLang));
}

void MainWindow::saveSettings()
{
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    if (isWindow()) st.setValue(QStringLiteral("ui/geometry"), saveGeometry());
    st.setValue(QStringLiteral("ui/splitter"), m_splitter->saveState());
    st.setValue(QStringLiteral("tts/autoGen"), m_actAutoGen->isChecked());
    st.setValue(QStringLiteral("ui/resumeOnAdd"), m_actResume->isChecked());
    st.setValue(QStringLiteral("ui/narrPreview"), m_actNarr->isChecked());
    st.setValue(QStringLiteral("tts/autoFit"), m_autoFit->isChecked());
    st.setValue(QStringLiteral("tts/maxTempo"), m_maxTempo->value());
    st.setValue(QStringLiteral("lang/narration"), m_narrLang);
    st.setValue(QStringLiteral("lang/target"), m_targetLang);
}

// =====================================================================
//  Video
// =====================================================================

qint64 MainWindow::videoDurationMs() const
{
    if (m_videoInfo.durationMs > 0)
        return m_videoInfo.durationMs;
    return m_player->duration();
}

void MainWindow::openVideoDialog()
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Abrir video"), lastDir(QStringLiteral("video")),
        tr("Videos (*.mp4 *.mkv *.webm *.avi *.mov *.m4v);;Todos los archivos (*)"));
    if (!file.isEmpty())
        loadVideo(file);
}

bool MainWindow::loadVideo(const QString &path)
{
    const MediaTools::ProbeInfo info = MediaTools::probe(path);
    if (!info.ok) {
        QMessageBox::warning(this, tr("Abrir video"), tr("No se pudo leer el video:\n%1").arg(info.error));
        return false;
    }
    if (!info.hasVideo) {
        QMessageBox::warning(this, tr("Abrir video"), tr("El archivo no tiene pista de video."));
        return false;
    }
    stopNarration();
    rememberDir(QStringLiteral("video"), path);
    const bool changed = (QFileInfo(path).absoluteFilePath() != QFileInfo(m_videoPath).absoluteFilePath());
    m_videoPath = QFileInfo(path).absoluteFilePath();
    m_videoInfo = info;
    m_player->setSource(QUrl::fromLocalFile(m_videoPath));
    m_videoStack->setCurrentIndex(1);
    m_timeline->setDuration(info.durationMs);
    m_timeline->zoomToFit();
    seekTo(0);
    if (m_editId < 0) m_markMs = 0;
    if (changed && !m_segs.isEmpty())
        setModified(true);
    refreshAll();
    updateTitle();
    status(tr("Video: %1 · %2 · %3%4")
               .arg(QFileInfo(path).fileName(), MediaTools::formatClock(info.durationMs), info.videoCodec,
                    info.hasAudio ? tr(" · con audio") : tr(" · sin audio")));
    return true;
}

void MainWindow::togglePlay()
{
    if (m_player->playbackState() != QMediaPlayer::PlayingState && !savePendingText()) return;
    if (m_videoPath.isEmpty())
        return;
    if (m_previewPlaying) {
        m_narrPlayer->stop();
        m_previewPlaying = false;
        m_btnPreview->setText(tr("Probar voz"));
    }
    if (m_player->playbackState() == QMediaPlayer::PlayingState)
        m_player->pause();
    else
        m_player->play();
}

void MainWindow::seekTo(qint64 ms)
{
    if (m_videoPath.isEmpty())
        return;
    const qint64 dur = videoDurationMs();
    ms = std::clamp<qint64>(ms, 0, dur > 0 ? dur : ms);
    m_player->setPosition(ms);
    if (m_editId < 0 && m_editor->toPlainText().trimmed().isEmpty() && !m_startEdit->isModified()) {
        m_markMs = ms;
        updateEditorLabel();
    }
    m_timeline->setPosition(ms, false);
    m_lblTime->setText(MediaTools::formatClock(ms) + QStringLiteral(" / ") + MediaTools::formatClock(dur));
    syncNarration(true);
}

void MainWindow::seekRelative(qint64 deltaMs)
{
    seekTo(m_player->position() + deltaMs);
}

void MainWindow::onTick()
{
    const qint64 pos = m_player->position();
    const bool playing = m_player->playbackState() == QMediaPlayer::PlayingState;
    m_timeline->setPosition(pos, playing);
    m_lblTime->setText(MediaTools::formatClock(pos) + QStringLiteral(" / ") + MediaTools::formatClock(videoDurationMs()));
    if (playing)
        syncNarration(false);
}

// =====================================================================
//  Idiomas
// =====================================================================

void MainWindow::updateLangLabels()
{
    // Combo de idioma de la voz
    {
        const QSignalBlocker b(m_narrCombo);
        m_narrCombo->clear();
        for (const Lang::Info &li : Lang::all()) {
            if (li.code == m_srcLang)
                m_narrCombo->addItem(tr("%1 (texto del guion)").arg(li.name), li.code);
            else
                m_narrCombo->addItem(tr("%1 (traducción)").arg(li.name), li.code);
        }
        m_narrCombo->setCurrentIndex(std::max(0, m_narrCombo->findData(m_narrLang)));
    }
    if (auto *script = findChild<QComboBox *>("scriptLanguage")) {
        const QSignalBlocker blocker(script);
        script->setCurrentIndex(script->findData(m_srcLang));
        script->setEnabled(m_segs.isEmpty());
    }
    for (QAction *a : m_targetGroup->actions()) {
        a->setVisible(a->data().toString() != m_srcLang);
        a->setChecked(a->data().toString() == m_targetLang);
    }

    const QString src = Lang::name(m_srcLang);
    const QString dst = Lang::name(m_targetLang);
    const QString speaker = QStringLiteral(" 🔊");
    m_srcLabel->setText(QStringLiteral("<b>%1</b>%2").arg(src, narratingTranslation() ? QString() : speaker));
    m_trLabel->setText(QStringLiteral("<b>%1</b>%2").arg(dst, narratingTranslation() ? speaker : QString()));
    m_trEditor->setPlaceholderText(m_trCfg.automatic()
                                       ? tr("Traducción al %1 (vacío = se traduce sola)").arg(dst.toLower())
                                       : tr("Traducción al %1 (opcional; Traducción → Traducir con IA externa)")
                                             .arg(dst.toLower()));
    m_table->setHorizontalHeaderLabels({QStringLiteral("#"), tr("Inicio"), tr("Voz"),
                                        src + (narratingTranslation() ? QString() : speaker),
                                        dst + (narratingTranslation() ? speaker : QString())});
    m_actSrtSrc->setText(tr("Exportar subtítulos en %1 (.srt)…").arg(src.toLower()));
    m_actSrtTr->setText(tr("Exportar subtítulos en %1 (.srt)…").arg(dst.toLower()));
    m_actAiTranslate->setText(tr("Traducir al %1 con IA externa (copiar y pegar)…").arg(dst.toLower()));
    m_actTranslateMissing->setText(tr("Traducir automáticamente las frases que faltan"));
    m_actTranslateMissing->setEnabled(m_trCfg.automatic());
    m_actClearTr->setText(tr("Borrar las traducciones al %1…").arg(dst.toLower()));
    m_btnTranslateOne->setEnabled(m_trCfg.automatic());
    m_btnTranslateOne->setToolTip(m_trCfg.automatic()
                                      ? tr("Traducir con %1 (Ctrl+T)").arg(m_trCfg.describe())
                                      : tr("Configurá un traductor automático en Traducción → Configurar "
                                           "traductor, o usá «Traducir con IA externa»"));
}

void MainWindow::onNarrLangChanged()
{
    const QString lang = m_narrCombo->currentData().toString();
    if (lang.isEmpty() || lang == m_narrLang)
        return;
    autoCommitPending();
    stopNarration();
    m_voices.insert(m_narrLang, currentTts());
    m_narrLang = lang;
    if (lang != m_srcLang)
        m_targetLang = lang;
    QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("lang/narration"), m_narrLang);
    QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("lang/target"), m_targetLang);
    updateLangLabels();
    if (m_editId >= 0)
        m_trEditor->setPlainText(m_segs.value(indexOfId(m_editId)).tr.value(m_targetLang));
    applyTts(ttsForLang(m_narrLang));
    if (!m_segs.isEmpty())
        setModified(true);

    int missing = 0;
    for (const Segment &s : m_segs)
        if (narrText(s).isEmpty())
            ++missing;
    if (missing > 0)
        status(tr("Voz en %1: faltan %n traducción(es). Usá el menú Traducción.", nullptr, missing)
                   .arg(Lang::name(m_narrLang).toLower()),
               12000);
}

void MainWindow::setTargetLang(const QString &code)
{
    if (code == m_srcLang)
        return;
    if (narratingTranslation() && code != m_narrLang) {
        // Si se narra la traducción, la voz sigue al idioma elegido
        m_narrCombo->setCurrentIndex(m_narrCombo->findData(code));
        return;
    }
    autoCommitPending();
    m_targetLang = code;
    QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("lang/target"), m_targetLang);
    updateLangLabels();
    if (m_editId >= 0)
        m_trEditor->setPlainText(m_segs.value(indexOfId(m_editId)).tr.value(m_targetLang));
    else
        m_trEditor->clear();
    refreshAll();
}

// =====================================================================
//  Voz
// =====================================================================

TtsSettings MainWindow::currentTts() const
{
    TtsSettings s;
    s.engine = m_engine->currentData().toString();
    if (s.engine == QLatin1String("piper"))
        s.voice = m_voice->currentData().toString();
    else
        s.voice = m_voice->currentText().trimmed();
    s.rate = std::round(m_rate->value() * 100.0) / 100.0;
    return s;
}

TtsSettings MainWindow::ttsForLang(const QString &lang) const
{
    if (m_voices.contains(lang))
        return m_voices.value(lang);
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    const QString base = QStringLiteral("tts/%1/").arg(lang);
    TtsSettings s;
    // Migración desde la 0.2.x (claves sin idioma = español)
    if (lang == QLatin1String("es") && !st.contains(base + QStringLiteral("engine"))
        && st.contains(QStringLiteral("tts/engine"))) {
        s.engine = st.value(QStringLiteral("tts/engine")).toString();
        s.voice = st.value(QStringLiteral("tts/voice/") + s.engine).toString();
        s.rate = st.value(QStringLiteral("tts/rate"), 1.0).toDouble();
        return s;
    }
    s.engine = st.value(base + QStringLiteral("engine"), QStringLiteral("edge")).toString();
    s.voice = st.value(base + QStringLiteral("voice/") + s.engine, TtsService::defaultVoice(s.engine, lang)).toString();
    s.rate = st.value(base + QStringLiteral("rate"), 1.0).toDouble();
    return s;
}

QString MainWindow::voiceSummary() const
{
    const TtsSettings s = currentTts();
    const QString voice = s.engine == QLatin1String("piper") ? QFileInfo(s.voice).completeBaseName() : s.voice;
    return QStringLiteral("%1 · %2 · %3").arg(Lang::name(m_narrLang), engineName(s.engine), voice);
}

void MainWindow::applyTts(const TtsSettings &s)
{
    {
        const QSignalBlocker b1(m_engine);
        const QSignalBlocker b2(m_voice);
        const QSignalBlocker b3(m_rate);
        const int idx = m_engine->findData(s.engine);
        m_engine->setCurrentIndex(idx >= 0 ? idx : 0);
        m_rate->setValue(s.rate);
        fillVoices();
        if (s.engine == QLatin1String("piper")) {
            int vi = m_voice->findData(s.voice);
            if (vi < 0 && !s.voice.isEmpty() && QFileInfo::exists(s.voice)) {
                m_voice->addItem(QFileInfo(s.voice).completeBaseName(), s.voice);
                vi = m_voice->count() - 1;
            }
            if (vi >= 0)
                m_voice->setCurrentIndex(vi);
        } else if (!s.voice.isEmpty()) {
            m_voice->setCurrentText(s.voice);
        }
    }
    m_voices.insert(m_narrLang, currentTts());
    updateEngineHint();
    refreshAll();
}

void MainWindow::fillVoices()
{
    const QString engine = m_engine->currentData().toString();
    const QSignalBlocker b(m_voice);
    m_voice->clear();
    if (engine == QLatin1String("edge")) {
        m_voice->setEditable(true);
        QStringList list = TtsService::defaultEdgeVoices(m_narrLang);
        for (const QString &v : m_edgeVoices)
            if (TtsService::edgeVoiceMatches(v, m_narrLang) && !list.contains(v))
                list << v;
        m_voice->addItems(list);
        m_voiceTool->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
        m_voiceTool->setToolTip(tr("Descargar la lista completa de voces de Edge TTS"));
        m_voiceTool->show();
    } else if (engine == QLatin1String("piper")) {
        m_voice->setEditable(false);
        const auto models = TtsService::scanPiperModels(m_piperDirs, m_narrLang);
        for (const auto &m : models) {
            m_voice->addItem(m.first, m.second);
            m_voice->setItemData(m_voice->count() - 1, m.second, Qt::ToolTipRole);
        }
        m_voiceTool->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
        m_voiceTool->setToolTip(tr("Elegir carpeta de modelos .onnx"));
        m_voiceTool->show();
    } else {
        m_voice->setEditable(true);
        m_voice->addItems(TtsService::espeakVoices(m_narrLang));
        m_voiceTool->hide();
    }
}

void MainWindow::onEngineChanged()
{
    const QString engine = m_engine->currentData().toString();
    fillVoices();
    const QString saved = QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"))
                              .value(QStringLiteral("tts/%1/voice/%2").arg(m_narrLang, engine),
                                     TtsService::defaultVoice(engine, m_narrLang))
                              .toString();
    if (!saved.isEmpty()) {
        const QSignalBlocker b(m_voice);
        if (engine == QLatin1String("piper")) {
            const int vi = m_voice->findData(saved);
            if (vi >= 0)
                m_voice->setCurrentIndex(vi);
        } else {
            m_voice->setCurrentText(saved);
        }
    }
    updateEngineHint();
    onTtsParamsChanged();
}

void MainWindow::onTtsParamsChanged()
{
    const TtsSettings s = currentTts();
    m_voices.insert(m_narrLang, s);
    QSettings st(QStringLiteral("essora"), QStringLiteral("luvarek-narrator"));
    const QString base = QStringLiteral("tts/%1/").arg(m_narrLang);
    st.setValue(base + QStringLiteral("engine"), s.engine);
    st.setValue(base + QStringLiteral("voice/") + s.engine, s.voice);
    st.setValue(base + QStringLiteral("rate"), s.rate);
    stopNarration();
    if (!m_segs.isEmpty())
        setModified(true);
    refreshAll();
}

void MainWindow::updateEngineHint()
{
    const QString engine = m_engine->currentData().toString();
    QString hint;
    if (!TtsService::engineAvailable(engine, &hint)) {
        m_hint->setText(hint);
        m_hint->show();
        return;
    }
    if (engine == QLatin1String("piper") && m_voice->count() == 0) {
        m_hint->setText(tr("No hay modelos de Piper. Descargá un .onnx y su .onnx.json desde "
                           "<a href='https://huggingface.co/rhasspy/piper-voices/tree/main'>rhasspy/piper-voices</a> "
                           "en ~/.local/share/piper-voices o elegí otra carpeta."));
        m_hint->show();
        return;
    }
    m_hint->hide();
}

void MainWindow::onVoiceToolClicked()
{
    const QString engine = m_engine->currentData().toString();
    if (engine == QLatin1String("edge")) {
        m_voiceTool->setEnabled(false);
        status(tr("Descargando lista de voces de Edge…"));
        m_tts->fetchEdgeVoices();
    } else if (engine == QLatin1String("piper")) {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Carpeta con modelos .onnx de Piper"),
                                                              m_piperDirs.value(0, QDir::homePath()));
        if (dir.isEmpty())
            return;
        m_piperDirs.removeAll(dir);
        m_piperDirs.prepend(dir);
        QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).setValue(QStringLiteral("tts/piperDirs"), m_piperDirs);
        fillVoices();
        updateEngineHint();
        onTtsParamsChanged();
    }
}

void MainWindow::generateAll()
{
    if (!savePendingText()) return;
    const TtsSettings s = currentTts();
    QString hint;
    if (!TtsService::engineAvailable(s.engine, &hint)) {
        QMessageBox::warning(this, tr("Motor de voz"), hint);
        return;
    }
    int queued = 0, missing = 0;
    for (const Segment &seg : m_segs) {
        const QString text = narrText(seg);
        if (text.isEmpty()) {
            ++missing;
            continue;
        }
        if (TtsService::cachedDurationMs(s, text) > 0)
            continue;
        m_tts->enqueue(s, text);
        ++queued;
    }
    if (missing > 0)
        status(tr("%n frase(s) sin traducción no se generan: traducilas primero (menú Traducción).", nullptr, missing),
               12000);
    else if (queued == 0)
        status(tr("Todas las voces ya están generadas."));
    refreshTable();
}

void MainWindow::previewEditorVoice()
{
    if (m_previewPlaying) {
        m_narrPlayer->stop();
        m_previewPlaying = false;
        m_btnPreview->setText(tr("Probar voz"));
        return;
    }
    QString text = (narratingTranslation() ? m_trEditor : m_editor)->toPlainText().trimmed();
    if (text.isEmpty() && m_editId >= 0)
        text = narrText(m_segs.value(indexOfId(m_editId)));
    if (text.isEmpty()) {
        status(narratingTranslation() ? tr("Falta la traducción al %1 (Ctrl+T o menú Traducción).")
                                            .arg(Lang::name(m_narrLang).toLower())
                                      : tr("Escribí algo en el editor para probar la voz."));
        return;
    }
    const TtsSettings s = currentTts();
    QString hint;
    if (!TtsService::engineAvailable(s.engine, &hint)) {
        QMessageBox::warning(this, tr("Motor de voz"), hint);
        return;
    }
    if (TtsService::cachedDurationMs(s, text) > 0) {
        playClip(TtsService::clipPath(s, text));
        return;
    }
    m_previewPath = TtsService::clipPath(s, text);
    m_previewKey = m_tts->enqueue(s, text);
    status(tr("Generando vista previa…"));
}

void MainWindow::playClip(const QString &path)
{
    stopNarration();
    if (m_player->playbackState() == QMediaPlayer::PlayingState)
        m_player->pause();
    m_previewPlaying = true;
    m_narrPendingSeek = false;
    m_narrKey.clear();
    m_narrPlayer->setPlaybackRate(1.0);
    m_narrPlayer->setSource(QUrl::fromLocalFile(path));
    m_narrPlayer->play();
    m_btnPreview->setText(tr("Detener"));
    status(tr("Reproduciendo vista previa…"), 3000);
}

// =====================================================================
//  Traducción
// =====================================================================

QList<TranslationItem> MainWindow::translationItems(bool onlyMissing) const
{
    QList<TranslationItem> items;
    const qint64 video = videoDurationMs();
    for (int i = 0; i < m_segs.size(); ++i) {
        const Segment &s = m_segs.at(i);
        if (s.text.trimmed().isEmpty())
            continue;
        if (onlyMissing && !s.tr.value(m_targetLang).isEmpty())
            continue;
        TranslationItem it;
        it.number = i + 1;
        it.text = s.text;
        if (i + 1 < m_segs.size())
            it.maxSeconds = (m_segs.at(i + 1).startMs - s.startMs - ProjectIO::kGapMs) / 1000.0;
        else if (video > 0)
            it.maxSeconds = (video - s.startMs) / 1000.0;
        items.append(it);
    }
    return items;
}

void MainWindow::translateCurrent()
{
    if (!m_trCfg.automatic()) {
        QMessageBox box(QMessageBox::Information, tr("Traductor"),
                        tr("No hay un traductor automático configurado.\n\nPodés usar «Traducir con IA externa» "
                           "(copiar y pegar en Claude, ChatGPT…) o configurar DeepL u Ollama."),
                        QMessageBox::Close, this);
        QPushButton *ai = box.addButton(tr("Traducir con IA externa…"), QMessageBox::AcceptRole);
        QPushButton *cfg = box.addButton(tr("Configurar…"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == ai)
            openAiTranslate();
        else if (box.clickedButton() == cfg)
            openTranslatorSettings();
        return;
    }
    const QString text = m_editor->toPlainText().simplified();
    if (text.isEmpty()) {
        status(tr("Escribí primero el texto en %1.").arg(Lang::name(m_srcLang).toLower()));
        return;
    }
    if (m_translator->isBusy()) {
        status(tr("Ya hay una traducción en curso."));
        return;
    }
    // Se traduce lo que está escrito en el editor (aunque la frase todavía no se haya agregado)
    m_trRequest.clear();
    m_trRequest.insert(0, TrRequest{-2, text}); // -2 = resultado va al editor
    m_trRequestLang = m_targetLang;
    m_trInteractive = false;
    TranslationItem it;
    it.number = 0;
    it.text = text;
    m_btnTranslateOne->setEnabled(false);
    status(tr("Traduciendo…"));
    m_translator->translate(m_trCfg, {it}, m_srcLang, m_targetLang);
}

void MainWindow::translateMissing()
{
    autoCommitPending();
    if (!m_trCfg.automatic()) {
        openAiTranslate();
        return;
    }
    QList<int> ids;
    for (const Segment &s : m_segs)
        if (s.tr.value(m_targetLang).isEmpty() && !s.text.trimmed().isEmpty())
            ids << s.id;
    if (ids.isEmpty()) {
        status(tr("Todas las frases ya tienen traducción al %1.").arg(Lang::name(m_targetLang).toLower()));
        return;
    }
    requestTranslation(ids, true);
}

void MainWindow::requestTranslation(const QList<int> &ids, bool interactive)
{
    if (!m_trCfg.automatic() || ids.isEmpty())
        return;
    if (m_translator->isBusy()) {
        for (int id : ids)
            if (!m_trQueue.contains(id))
                m_trQueue << id;
        return;
    }
    m_trRequest.clear();
    m_trRequestLang = m_targetLang;
    m_trInteractive = interactive;
    QList<TranslationItem> items;
    const QList<TranslationItem> all = translationItems(false);
    for (const TranslationItem &it : all) {
        const Segment &s = m_segs.at(it.number - 1);
        if (!ids.contains(s.id))
            continue;
        m_trRequest.insert(it.number, TrRequest{s.id, s.text});
        items << it;
    }
    if (items.isEmpty())
        return;
    if (interactive) {
        m_trProgress = new QProgressDialog(tr("Traduciendo al %1 con %2…")
                                               .arg(Lang::name(m_targetLang).toLower(), m_trCfg.describe()),
                                           tr("Cancelar"), 0, static_cast<int>(items.size()), this);
        m_trProgress->setWindowModality(Qt::WindowModal);
        m_trProgress->setMinimumDuration(0);
        m_trProgress->setAutoClose(false);
        m_trProgress->setAutoReset(false);
        connect(m_trProgress, &QProgressDialog::canceled, m_translator, &Translator::cancel);
        m_trProgress->show();
    } else {
        status(tr("Traduciendo %n frase(s)…", nullptr, static_cast<int>(items.size())));
    }
    m_translator->translate(m_trCfg, items, m_srcLang, m_targetLang);
}

void MainWindow::onTranslated(const QMap<int, QString> &results, const QString &error)
{
    m_btnTranslateOne->setEnabled(m_trCfg.automatic());
    if (m_trProgress) {
        m_trProgress->disconnect(this);
        m_trProgress->close();
        m_trProgress->deleteLater();
    }
    const TtsSettings tts = currentTts();
    const bool autoGen = m_actAutoGen->isChecked() && TtsService::engineAvailable(tts.engine)
                         && m_narrLang == m_trRequestLang;
    int applied = 0;
    bool undoPushed = false;
    for (auto it = results.begin(); it != results.end(); ++it) {
        const TrRequest req = m_trRequest.value(it.key());
        if (req.id == -2) { // texto del editor
            if (m_editor->toPlainText().simplified() == req.source && m_targetLang == m_trRequestLang)
                m_trEditor->setPlainText(it.value());
            ++applied;
            continue;
        }
        const int idx = indexOfId(req.id);
        if (idx < 0 || m_segs.at(idx).text != req.source)
            continue; // la frase cambió o se borró mientras se traducía
        if (!undoPushed) {
            pushUndo();
            undoPushed = true;
        }
        m_segs[idx].tr.insert(m_trRequestLang, it.value());
        if (m_editId == req.id && m_targetLang == m_trRequestLang)
            m_trEditor->setPlainText(it.value());
        if (autoGen)
            m_tts->enqueue(tts, it.value());
        ++applied;
    }
    m_trRequest.clear();
    refreshAll();

    if (!error.isEmpty()) {
        if (m_trInteractive)
            QMessageBox::warning(this, tr("Traducción"),
                                 applied > 0 ? tr("Se tradujeron %1 frases, pero hubo un problema:\n\n%2")
                                                   .arg(applied)
                                                   .arg(error)
                                             : error);
        else
            status(tr("Traducción: %1").arg(error.section(QLatin1Char('\n'), 0, 0)), 15000);
    } else if (applied > 0) {
        status(tr("%n frase(s) traducida(s) al %1.", nullptr, applied).arg(Lang::name(m_trRequestLang).toLower()));
    }

    if (!m_trQueue.isEmpty()) {
        const QList<int> next = m_trQueue;
        m_trQueue.clear();
        requestTranslation(next, false);
    }
}

void MainWindow::openAiTranslate()
{
    autoCommitPending();
    const QList<TranslationItem> all = translationItems(false);
    if (all.isEmpty()) {
        status(tr("No hay frases para traducir."));
        return;
    }
    AiTranslateDialog dlg(all, translationItems(true), m_srcLang, m_targetLang, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QMap<int, QString> res = dlg.results();
    if (res.isEmpty())
        return;
    pushUndo();
    const TtsSettings tts = currentTts();
    const bool autoGen = m_actAutoGen->isChecked() && TtsService::engineAvailable(tts.engine)
                         && m_narrLang == m_targetLang;
    int applied = 0;
    for (auto it = res.begin(); it != res.end(); ++it) {
        const int idx = it.key() - 1;
        if (idx < 0 || idx >= m_segs.size())
            continue;
        m_segs[idx].tr.insert(m_targetLang, it.value());
        if (autoGen)
            m_tts->enqueue(tts, it.value());
        ++applied;
    }
    if (m_editId >= 0)
        m_trEditor->setPlainText(m_segs.value(indexOfId(m_editId)).tr.value(m_targetLang));
    refreshAll();
    status(tr("Aplicadas %1 traducciones al %2.%3")
               .arg(applied)
               .arg(Lang::name(m_targetLang).toLower())
               .arg(m_narrLang == m_targetLang ? QString() : tr(" Elegí «%1» en Idioma de la voz para narrarlas.")
                                                                 .arg(Lang::name(m_targetLang))),
           12000);
}

void MainWindow::openTranslatorSettings()
{
    TranslatorSettingsDialog dlg(m_trCfg, m_srcLang, m_targetLang, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_trCfg = dlg.config();
    m_trCfg.save();
    updateLangLabels();
    status(tr("Traductor: %1").arg(m_trCfg.describe()));
}

void MainWindow::clearTranslations()
{
    int n = 0;
    for (const Segment &s : m_segs)
        if (s.tr.contains(m_targetLang))
            ++n;
    if (n == 0)
        return;
    if (QMessageBox::question(this, tr("Borrar traducciones"),
                              tr("¿Borrar las %1 traducciones al %2? (Ctrl+Z para deshacer)")
                                  .arg(n)
                                  .arg(Lang::name(m_targetLang).toLower()))
        != QMessageBox::Yes)
        return;
    pushUndo();
    for (Segment &s : m_segs)
        s.tr.remove(m_targetLang);
    m_trEditor->clear();
    refreshAll();
}

// =====================================================================
//  Narración sincronizada (vista previa sin exportar)
// =====================================================================

void MainWindow::stopNarration()
{
    if (!m_previewPlaying)
        m_narrPlayer->stop();
    m_narrKey.clear();
    m_narrPendingSeek = false;
    applyVideoVolume(false);
}

void MainWindow::applyVideoVolume(bool speaking)
{
    if (!m_actNarr || !m_actNarr->isChecked()) {
        m_audioOut->setVolume(1.0f);
        return;
    }
    const float orig = static_cast<float>(m_previewOrigVol) / 100.0f;
    switch (m_previewMode) {
    case ExportOptions::Replace:
        m_audioOut->setVolume(0.0f);
        break;
    case ExportOptions::Mix:
        m_audioOut->setVolume(std::min(1.0f, orig));
        break;
    default:
        m_audioOut->setVolume(std::min(1.0f, speaking ? orig * 0.2f : orig));
        break;
    }
}

void MainWindow::syncNarration(bool force)
{
    if (m_previewPlaying || !m_actNarr || !m_actNarr->isChecked()) {
        if (!m_previewPlaying)
            applyVideoVolume(false);
        return;
    }
    if (m_player->playbackState() != QMediaPlayer::PlayingState) {
        if (m_narrPlayer->playbackState() == QMediaPlayer::PlayingState)
            m_narrPlayer->pause();
        if (force) {
            m_narrKey.clear();
            m_narrPlayer->stop();
        }
        return;
    }

    const qint64 pos = m_player->position();
    int idx = -1;
    for (int i = 0; i < m_segs.size(); ++i) {
        if (m_clipMs.value(i) <= 0)
            continue;
        const qint64 st = m_segs.at(i).startMs;
        if (pos >= st && pos < st + m_timings.value(i).effectiveMs)
            idx = i;
    }
    if (idx < 0) {
        if (!m_narrKey.isEmpty()) {
            m_narrPlayer->stop();
            m_narrKey.clear();
        }
        applyVideoVolume(false);
        return;
    }

    const TtsSettings s = currentTts();
    const Segment &seg = m_segs.at(idx);
    const QString text = m_narrTexts.value(idx);
    const QString key = TtsService::cacheKey(s, text);
    const double tempo = m_timings.value(idx).tempo;
    const qint64 offset = static_cast<qint64>((pos - seg.startMs) * tempo);

    if (key != m_narrKey) {
        m_narrKey = key;
        m_narrStartMs = seg.startMs;
        m_narrTempo = tempo;
        m_narrPendingSeek = offset > 150;
        m_narrPlayer->setSource(QUrl::fromLocalFile(TtsService::clipPath(s, text)));
        m_narrPlayer->setPlaybackRate(tempo);
        m_narrPlayer->play();
    } else if (m_narrPlayer->mediaStatus() != QMediaPlayer::EndOfMedia || force) {
        if (force || std::abs(m_narrPlayer->position() - offset) > 400)
            m_narrPlayer->setPosition(offset);
        if (m_narrPlayer->playbackState() != QMediaPlayer::PlayingState)
            m_narrPlayer->play();
    }
    applyVideoVolume(true);
}

// =====================================================================
//  Guion
// =====================================================================

int MainWindow::indexOfId(int id) const
{
    for (int i = 0; i < m_segs.size(); ++i)
        if (m_segs.at(i).id == id)
            return i;
    return -1;
}

void MainWindow::assignIds(QList<Segment> &segs)
{
    for (Segment &s : segs)
        s.id = m_nextId++;
}

void MainWindow::pushUndo()
{
    m_undo.append(m_segs);
    if (m_undo.size() > kMaxUndo)
        m_undo.removeFirst();
    m_redo.clear();
    setModified(true);
}

void MainWindow::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_segs);
    m_segs = m_undo.takeLast();
    const int restoredId = m_editId;
    m_editId = -1;
    m_editor->clear();
    m_trEditor->clear();
    m_startEdit->setModified(false);
    refreshAll();
    if (indexOfId(restoredId) < 0)
        newSegmentMode();
    else
        selectSegment(restoredId, false);
    setModified(true);
    refreshAll();
    status(tr("Deshecho."), 2000);
}

void MainWindow::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_segs);
    m_segs = m_redo.takeLast();
    const int restoredId = m_editId;
    m_editId = -1;
    m_editor->clear();
    m_trEditor->clear();
    m_startEdit->setModified(false);
    refreshAll();
    if (indexOfId(restoredId) < 0)
        newSegmentMode();
    else
        selectSegment(restoredId, false);
    setModified(true);
    refreshAll();
    status(tr("Rehecho."), 2000);
}

void MainWindow::newSegmentMode()
{
    autoCommitPending();
    m_editId = -1;
    {
        const QSignalBlocker b(m_table);
        m_table->clearSelection();
    }
    m_timeline->setSelectedId(-1);
    m_startEdit->setModified(false);
    m_editor->clear();
    m_trEditor->clear();
    updateEditorLabel();
}

bool MainWindow::savePendingText()
{
    if (m_editId >= 0) {
        if (m_startEdit->isModified()) {
            applyStartTime();
            if (m_startEdit->isModified()) return false;
        }
        autoCommitPending();
        return true;
    }
    if (m_editor->toPlainText().trimmed().isEmpty())
        return true;
    const int count = m_segs.size();
    commitEditor();
    return m_segs.size() > count;
}

void MainWindow::captureNew()
{
    if (m_videoPath.isEmpty()) {
        status(tr("Primero abrí un video."));
        return;
    }
    const qint64 pos = m_player->position();
    if (!savePendingText()) return;
    m_player->pause();
    m_editId = -1;
    m_editor->clear();
    m_trEditor->clear();
    {
        const QSignalBlocker b(m_table);
        m_table->clearSelection();
    }
    m_timeline->setSelectedId(-1);
    m_markMs = pos;
    m_startEdit->setModified(false);
    updateEditorLabel();
    m_editor->setFocus();
}

void MainWindow::applyStartTime()
{
    qint64 ms = 0;
    if (!MediaTools::parseClock(m_startEdit->text(), ms) || ms < 0 ||
        (videoDurationMs() > 0 && ms >= videoDurationMs())) {
        status(tr("Tiempo inválido. Usá mm:ss.d (por ejemplo 01:23.4)."));
        return;
    }
    const int idx = indexOfId(m_editId);
    if (idx < 0) {
        m_markMs = ms;
        updateEditorLabel();
    } else {
        autoCommitPending();
        const int row = indexOfId(m_editId);
        if (row >= 0 && m_segs.at(row).startMs != ms) {
            pushUndo();
            m_segs[row].startMs = ms;
            ProjectIO::sortSegments(m_segs);
            refreshAll();
        }
    }
    m_startEdit->setText(MediaTools::formatClock(ms));
    seekTo(ms);
}

// Aplica al segmento en edición lo escrito en los dos editores. Devuelve true si cambió algo.
bool MainWindow::autoCommitPending()
{
    if (m_editId < 0)
        return false;
    const int idx = indexOfId(m_editId);
    if (idx < 0)
        return false;
    const QString text = m_editor->toPlainText().simplified();
    const QString trText = m_trEditor->toPlainText().simplified();
    const Segment &seg = m_segs.at(idx);
    if (text.isEmpty() || (text == seg.text && trText == seg.tr.value(m_targetLang)))
        return false;

    const bool textChanged = (text != seg.text);
    const bool trUntouched = (trText == seg.tr.value(m_targetLang));
    pushUndo();
    Segment &s = m_segs[idx];
    s.text = text;
    if (trText.isEmpty())
        s.tr.remove(m_targetLang);
    else
        s.tr.insert(m_targetLang, trText);

    // Cambió el original pero no la traducción: la traducción quedó vieja
    bool retranslate = false;
    if (textChanged && trUntouched && m_trCfg.automatic() && m_trCfg.autoTranslate) {
        s.tr.remove(m_targetLang);
        retranslate = true;
    } else if (textChanged && trUntouched && !trText.isEmpty()) {
        status(tr("Cambiaste el texto original: revisá que la traducción siga correspondiendo."), 10000);
    }
    if (retranslate || (s.tr.value(m_targetLang).isEmpty() && m_trCfg.automatic() && m_trCfg.autoTranslate))
        requestTranslation({s.id}, false);

    const TtsSettings tts = currentTts();
    const QString narrated = narrText(s);
    if (!narrated.isEmpty() && m_actAutoGen->isChecked() && TtsService::engineAvailable(tts.engine))
        m_tts->enqueue(tts, narrated);
    refreshAll();
    return true;
}

void MainWindow::commitEditor()
{
    if (m_startEdit->isModified()) {
        qint64 ms = 0;
        if (!MediaTools::parseClock(m_startEdit->text(), ms) || ms < 0 ||
            (videoDurationMs() > 0 && ms >= videoDurationMs())) {
            status(tr("Tiempo inválido. Usá mm:ss.d (por ejemplo 01:23.4)."));
            return;
        }
        applyStartTime();
    }
    const QString text = m_editor->toPlainText().simplified();
    if (text.isEmpty()) {
        status(tr("Escribí el texto en %1.").arg(Lang::name(m_srcLang).toLower()));
        return;
    }

    if (m_editId >= 0) {
        const int idx = indexOfId(m_editId);
        if (idx < 0) {
            newSegmentMode();
            return;
        }
        if (autoCommitPending())
            status(tr("Frase #%1 actualizada.").arg(indexOfId(m_editId) + 1), 3000);
        return;
    }

    if (m_videoPath.isEmpty()) {
        status(tr("Primero abrí un video y marcá un punto con F5."));
        return;
    }
    for (const Segment &s : m_segs) {
        if (s.startMs == m_markMs) {
            if (QMessageBox::question(this, tr("Frase duplicada"),
                                      tr("Ya hay una frase que empieza en %1. ¿Agregar otra igual?")
                                          .arg(MediaTools::formatClock(m_markMs)))
                != QMessageBox::Yes)
                return;
            break;
        }
    }
    pushUndo();
    Segment seg;
    seg.id = m_nextId++;
    seg.startMs = m_markMs;
    seg.text = text;
    const QString trText = m_trEditor->toPlainText().simplified();
    if (!trText.isEmpty())
        seg.tr.insert(m_targetLang, trText);
    m_segs.append(seg);
    ProjectIO::sortSegments(m_segs);

    if (trText.isEmpty() && m_trCfg.automatic() && m_trCfg.autoTranslate)
        requestTranslation({seg.id}, false);
    const TtsSettings tts = currentTts();
    const QString narrated = narrText(seg);
    if (!narrated.isEmpty() && m_actAutoGen->isChecked() && TtsService::engineAvailable(tts.engine))
        m_tts->enqueue(tts, narrated);

    m_editor->clear();
    m_trEditor->clear();
    m_markMs = m_player->position();
    refreshAll();
    status(tr("Frase agregada en %1.").arg(MediaTools::formatClock(seg.startMs)), 3000);
    if (m_actResume->isChecked() && !m_videoPath.isEmpty()) {
        m_player->play();
        m_editor->setFocus();
    }
}

void MainWindow::deleteSelected()
{
    const int idx = indexOfId(m_editId);
    if (idx < 0)
        return;
    pushUndo();
    m_segs.removeAt(idx);
    m_editId = -1;
    m_startEdit->setModified(false);
    m_editor->clear();
    m_trEditor->clear();
    refreshAll();
    if (!m_segs.isEmpty())
        selectSegment(m_segs.at(std::min<int>(idx, m_segs.size() - 1)).id, false);
    else
        newSegmentMode();
    status(tr("Frase borrada (Ctrl+Z para deshacer)."), 3000);
}

void MainWindow::setSelectedStartToPlayhead()
{
    const qint64 pos = m_player->position();
    const int idx = indexOfId(m_editId);
    if (idx < 0) {
        m_markMs = pos;
        updateEditorLabel();
        return;
    }
    pushUndo();
    m_segs[idx].startMs = pos;
    ProjectIO::sortSegments(m_segs);
    refreshAll();
}

void MainWindow::nudgeSelected(qint64 deltaMs)
{
    const int idx = indexOfId(m_editId);
    if (idx < 0) {
        m_markMs = std::max<qint64>(0, m_markMs + deltaMs);
        updateEditorLabel();
        return;
    }
    pushUndo();
    m_segs[idx].startMs = std::max<qint64>(0, m_segs[idx].startMs + deltaMs);
    ProjectIO::sortSegments(m_segs);
    refreshAll();
    seekTo(m_segs.at(indexOfId(m_editId)).startMs);
}

void MainWindow::selectSegment(int id, bool seek)
{
    if (indexOfId(id) < 0)
        return;
    if (id == m_editId) {
        if (!savePendingText()) return;
        if (seek) seekTo(m_segs.at(indexOfId(id)).startMs);
        return;
    }
    if (!savePendingText()) { refreshTable(); return; }
    m_editId = id;
    const int row = indexOfId(id);
    if (row < 0) return;
    {
        const QSignalBlocker b(m_table);
        m_table->selectRow(row);
        m_table->scrollToItem(m_table->item(row, kColText));
    }
    m_timeline->setSelectedId(id);
    m_startEdit->setModified(false);
    m_editor->setPlainText(m_segs.at(row).text);
    m_trEditor->setPlainText(m_segs.at(row).tr.value(m_targetLang));
    updateEditorLabel();
    if (seek)
        seekTo(m_segs.at(row).startMs);
}

void MainWindow::selectAdjacent(int delta)
{
    if (m_segs.isEmpty())
        return;
    int idx = indexOfId(m_editId);
    if (idx < 0) {
        const qint64 pos = m_player->position();
        idx = (delta > 0) ? -1 : static_cast<int>(m_segs.size());
        for (int i = 0; i < m_segs.size(); ++i)
            if (m_segs.at(i).startMs <= pos)
                idx = (delta > 0) ? i : i + 1;
    }
    idx = std::clamp<int>(idx + delta, 0, m_segs.size() - 1);
    selectSegment(m_segs.at(idx).id, true);
}

void MainWindow::onTableSelectionChanged()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    const QTableWidgetItem *it = m_table->item(rows.first().row(), kColNum);
    if (!it)
        return;
    const int id = it->data(Qt::UserRole).toInt();
    if (id != m_editId)
        selectSegment(id, true);
}

void MainWindow::onTableItemChanged(QTableWidgetItem *item)
{
    if (m_refreshing || !item || item->column() != kColStart)
        return;
    const QTableWidgetItem *numItem = m_table->item(item->row(), kColNum);
    if (!numItem)
        return;
    const int idx = indexOfId(numItem->data(Qt::UserRole).toInt());
    qint64 ms = 0;
    if (idx < 0 || !MediaTools::parseClock(item->text(), ms)) {
        status(tr("Tiempo inválido. Usá mm:ss.d (por ejemplo 01:23.4)."));
        QTimer::singleShot(0, this, &MainWindow::refreshTable);
        return;
    }
    if (ms < 0 || (videoDurationMs() > 0 && ms >= videoDurationMs())) {
        status(tr("Tiempo inválido. Usá mm:ss.d (por ejemplo 01:23.4)."));
        QTimer::singleShot(0, this, &MainWindow::refreshTable);
        return;
    }
    if (ms == m_segs.at(idx).startMs)
        return;
    pushUndo();
    m_segs[idx].startMs = ms;
    ProjectIO::sortSegments(m_segs);
    QTimer::singleShot(0, this, &MainWindow::refreshAll);
}

void MainWindow::onTimelineMoved(int id, qint64 newStart)
{
    if (!savePendingText()) return;
    const int idx = indexOfId(id);
    if (idx < 0) return;
    pushUndo();
    m_segs[idx].startMs = newStart;
    ProjectIO::sortSegments(m_segs);
    refreshAll();
    selectSegment(id, true);
}

void MainWindow::refreshAll()
{
    const TtsSettings s = currentTts();
    m_narrTexts.clear();
    m_clipMs.clear();
    for (const Segment &seg : m_segs) {
        const QString text = TtsService::normalizeText(narrText(seg));
        m_narrTexts.append(text);
        m_clipMs.append(text.isEmpty() ? -1 : TtsService::cachedDurationMs(s, text));
    }
    m_timings = ProjectIO::computeTimings(m_segs, m_narrTexts, m_clipMs, s.rate, videoDurationMs(),
                                          m_autoFit->isChecked(), m_maxTempo->value());

    QList<TimelineItem> items;
    for (int i = 0; i < m_segs.size(); ++i) {
        const SegmentTiming &t = m_timings.at(i);
        const Segment &seg = m_segs.at(i);
        TimelineItem it{seg.id, seg.startMs, t.effectiveMs, t.estimated,
                        t.overlapMs, t.pastEndMs, m_narrTexts.at(i), QString()};
        if (!t.estimated && !t.missingText)
            it.audioPath = TtsService::clipPath(s, m_narrTexts.at(i));
        if (t.missingText) {
            it.durationMs = ProjectIO::estimateSpeechMs(seg.text, s.rate);
            it.text = tr("(sin traducción) %1").arg(seg.text);
        }
        items.append(it);
    }
    m_timeline->setItems(items);
    if (auto *script = findChild<QComboBox *>("scriptLanguage")) script->setEnabled(m_segs.isEmpty());
    m_timeline->setSelectedId(m_editId);
    refreshTable();
    updateEditorLabel();

    int ready = 0, overlaps = 0, missing = 0;
    for (const SegmentTiming &t : m_timings) {
        if (t.missingText)
            ++missing;
        else if (!t.estimated)
            ++ready;
        if (t.overlapMs > 0 || t.pastEndMs > 0)
            ++overlaps;
    }
    QString sum = tr("%n frase(s)", nullptr, static_cast<int>(m_segs.size()));
    if (!m_segs.isEmpty())
        sum += tr(" · %1 con voz").arg(ready);
    if (missing > 0)
        sum += tr(" · <span style='color:#e08a1e'><b>%n sin traducción</b></span>", nullptr, missing);
    if (overlaps > 0)
        sum += tr(" · <span style='color:#d94a4a'><b>%n con aviso(s)</b></span>", nullptr, overlaps);
    m_summary->setText(sum);
    m_actUndo->setEnabled(!m_undo.isEmpty());
    m_actRedo->setEnabled(!m_redo.isEmpty());
}

void MainWindow::refreshTable()
{
    m_refreshing = true;
    const QSignalBlocker b(m_table);
    const TtsSettings s = currentTts();
    m_table->setRowCount(static_cast<int>(m_segs.size()));
    int selRow = -1;
    const QColor warnBg(217, 74, 74, 70);
    const QColor endBg(224, 138, 30, 70);
    const QColor missBg(224, 138, 30, 45);
    const QColor dim = palette().color(QPalette::PlaceholderText);

    for (int i = 0; i < m_segs.size(); ++i) {
        const Segment &seg = m_segs.at(i);
        const SegmentTiming t = m_timings.value(i);

        auto *num = new QTableWidgetItem(QString::number(i + 1));
        num->setData(Qt::UserRole, seg.id);
        num->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        num->setTextAlignment(Qt::AlignCenter);

        auto *start = new QTableWidgetItem(MediaTools::formatClock(seg.startMs));
        start->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        start->setToolTip(tr("Doble clic para editar el tiempo (mm:ss.d)"));

        QString vtxt;
        QString vtip;
        if (t.missingText) {
            vtxt = tr("⚠ falta traducción");
            vtip = tr("No hay texto en %1 para esta frase. Traducila (Ctrl+T o menú Traducción).")
                       .arg(Lang::name(m_narrLang).toLower());
        } else if (t.estimated) {
            const bool queued = m_tts->isQueued(TtsService::cacheKey(s, m_narrTexts.value(i)));
            vtxt = (queued ? QStringLiteral("⏳ ") : QString()) + QStringLiteral("≈")
                   + MediaTools::formatSeconds(t.estimatedMs);
            vtip = queued ? tr("Generando voz…") : tr("Estimado: la voz todavía no se generó (Ctrl+G)");
        } else {
            vtxt = MediaTools::formatSeconds(t.clipMs);
            if (t.tempo > 1.001)
                vtxt += QStringLiteral(" ×%1").arg(t.tempo, 0, 'f', 2);
            vtip = tr("Duración real de la voz");
            if (t.tempo > 1.001)
                vtip += tr("; se acelera ×%1 para que entre").arg(t.tempo, 0, 'f', 2);
        }
        auto *voice = new QTableWidgetItem(vtxt);
        voice->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (t.estimated && !t.missingText)
            voice->setForeground(dim);

        auto *text = new QTableWidgetItem(seg.text);
        text->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        text->setToolTip(QStringLiteral("<p>%1</p>").arg(seg.text.toHtmlEscaped()));

        const QString trText = seg.tr.value(m_targetLang);
        auto *trItem = new QTableWidgetItem(trText.isEmpty() ? tr("— sin traducir —") : trText);
        trItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (trText.isEmpty()) {
            trItem->setForeground(dim);
            QFont f = trItem->font();
            f.setItalic(true);
            trItem->setFont(f);
        } else {
            trItem->setToolTip(QStringLiteral("<p>%1</p>").arg(trText.toHtmlEscaped()));
        }

        if (t.overlapMs > 0) {
            vtip += tr("\n⚠ Pisa a la frase siguiente por %1. Acortá el texto, subí la velocidad o "
                       "mové la siguiente frase.")
                        .arg(MediaTools::formatSeconds(t.overlapMs));
            voice->setText(QStringLiteral("⚠ ") + voice->text());
            for (QTableWidgetItem *it : {num, start, voice, text, trItem})
                it->setBackground(warnBg);
        } else if (t.pastEndMs > 0) {
            vtip += tr("\n⚠ Se pasa del final del video por %1 (se corta).")
                        .arg(MediaTools::formatSeconds(t.pastEndMs));
            voice->setText(QStringLiteral("⚠ ") + voice->text());
            for (QTableWidgetItem *it : {num, start, voice, text, trItem})
                it->setBackground(endBg);
        } else if (t.missingText) {
            for (QTableWidgetItem *it : {num, start, voice, text, trItem})
                it->setBackground(missBg);
        }
        voice->setToolTip(vtip);

        m_table->setItem(i, kColNum, num);
        m_table->setItem(i, kColStart, start);
        m_table->setItem(i, kColVoice, voice);
        m_table->setItem(i, kColText, text);
        m_table->setItem(i, kColTr, trItem);
        if (seg.id == m_editId)
            selRow = i;
    }
    if (selRow >= 0)
        m_table->selectRow(selRow);
    else
        m_table->clearSelection();
    m_refreshing = false;
}

void MainWindow::updateEditorLabel()
{
    const int idx = indexOfId(m_editId);
    if (idx >= 0) {
        if (!m_startEdit->isModified()) m_startEdit->setText(MediaTools::formatClock(m_segs.at(idx).startMs));
        m_editLabel->setText(tr("Texto %1 · %2").arg(idx + 1).arg(MediaTools::formatClock(m_segs.at(idx).startMs)));
        m_btnCommit->setText(tr("Actualizar (Ctrl+Enter)"));
    } else {
        if (!m_startEdit->isModified()) m_startEdit->setText(MediaTools::formatClock(m_markMs));
        m_editLabel->setText(tr("Nuevo texto %1 · %2").arg(m_segs.size() + 1).arg(MediaTools::formatClock(m_markMs)));
        m_btnCommit->setText(tr("Agregar (Ctrl+Enter)"));
    }
}

// =====================================================================
//  Proyecto
// =====================================================================

void MainWindow::setModified(bool m)
{
    if (m_modified == m)
        return;
    m_modified = m;
    updateTitle();
}

void MainWindow::updateTitle()
{
    QString name = m_projectPath.isEmpty() ? tr("Sin título") : QFileInfo(m_projectPath).fileName();
    if (!m_videoPath.isEmpty())
        name += QStringLiteral(" — ") + QFileInfo(m_videoPath).fileName();
    setWindowTitle(QStringLiteral("%1[*] · Luvarek Video Narrator %2")
                       .arg(name, QStringLiteral(LUVAREK_NARRATOR_VERSION)));
    setWindowModified(m_modified);
}

bool MainWindow::maybeSave()
{
    if (!savePendingText()) return false;
    if (!m_modified || m_segs.isEmpty())
        return true;
    const auto r = QMessageBox::warning(this, tr("Cambios sin guardar"),
                                        tr("El guion tiene cambios sin guardar. ¿Guardarlos?"),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Save)
        return saveProject();
    return r == QMessageBox::Discard;
}

void MainWindow::newProject()
{
    if (!maybeSave())
        return;
    stopNarration();
    m_player->stop();
    m_player->setSource(QUrl());
    m_videoStack->setCurrentIndex(0);
    m_videoPath.clear();
    m_videoInfo = MediaTools::ProbeInfo{};
    m_projectPath.clear();
    m_segs.clear();
    m_undo.clear();
    m_redo.clear();
    m_markMs = 0;
    m_timeline->setDuration(0);
    newSegmentMode();
    m_modified = false;
    refreshAll();
    updateTitle();
}

void MainWindow::openProjectDialog()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Abrir proyecto"), lastDir(QStringLiteral("project")),
                                                      tr("Proyecto de narración (*.json)"));
    if (!path.isEmpty())
        loadProject(path);
}

bool MainWindow::loadProject(const QString &path)
{
    if (!maybeSave())
        return false;
    ProjectData data;
    QString err;
    if (!ProjectIO::loadJson(path, data, err)) {
        QMessageBox::warning(this, tr("Abrir proyecto"), err);
        return false;
    }
    rememberDir(QStringLiteral("project"), path);
    stopNarration();
    m_segs = data.segments;
    assignIds(m_segs);
    m_undo.clear();
    m_redo.clear();
    m_editId = -1;
    m_projectPath = QFileInfo(path).absoluteFilePath();
    if (data.hasSettings) {
        m_srcLang = data.srcLang;
        m_voices = data.voices;
        m_narrLang = data.narrLang;
        m_targetLang = (data.narrLang != data.srcLang) ? data.narrLang : data.targetLang;
        if (m_targetLang == m_srcLang)
            m_targetLang = QStringLiteral("en");
        updateLangLabels();
        applyTts(ttsForLang(m_narrLang));
    }
    if (!data.videoPath.isEmpty()) {
        if (QFileInfo::exists(data.videoPath))
            loadVideo(data.videoPath);
        else
            QMessageBox::information(this, tr("Video no encontrado"),
                                     tr("No se encontró el video del proyecto:\n%1\n\nAbrilo con Ctrl+O.")
                                         .arg(data.videoPath));
    }
    newSegmentMode();
    m_modified = false;
    refreshAll();
    updateTitle();
    status(tr("Proyecto cargado: %n frase(s).", nullptr, static_cast<int>(m_segs.size())));
    return true;
}

bool MainWindow::writeProject(const QString &path)
{
    m_voices.insert(m_narrLang, currentTts());
    ProjectData data;
    data.videoPath = m_videoPath;
    data.hasSettings = true;
    data.srcLang = m_srcLang;
    data.narrLang = m_narrLang;
    data.targetLang = m_targetLang;
    data.voices = m_voices;
    data.segments = m_segs;
    QString err;
    if (!ProjectIO::saveJson(path, data, err)) {
        QMessageBox::critical(this, tr("Guardar proyecto"), tr("No se pudo guardar:\n%1").arg(err));
        return false;
    }
    m_projectPath = QFileInfo(path).absoluteFilePath();
    rememberDir(QStringLiteral("project"), path);
    m_modified = false;
    updateTitle();
    status(tr("Guardado en %1").arg(path));
    return true;
}

bool MainWindow::saveProject()
{
    if (!savePendingText()) return false;
    if (m_projectPath.isEmpty())
        return saveProjectAs();
    return writeProject(m_projectPath);
}

bool MainWindow::saveProjectAs()
{
    if (!savePendingText()) return false;
    QString suggested = m_projectPath;
    if (suggested.isEmpty()) {
        suggested = m_videoPath.isEmpty()
                        ? lastDir(QStringLiteral("project")) + QStringLiteral("/guion.json")
                        : QFileInfo(m_videoPath).absolutePath() + QLatin1Char('/')
                              + QFileInfo(m_videoPath).completeBaseName() + QStringLiteral("-guion.json");
    }
    QString path = QFileDialog::getSaveFileName(this, tr("Guardar proyecto"), suggested, tr("Proyecto (*.json)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive))
        path += QStringLiteral(".json");
    return writeProject(path);
}

void MainWindow::importScriptDialog()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Importar guion"), lastDir(QStringLiteral("project")),
                                                      tr("Guiones (*.json *.srt)"));
    if (!path.isEmpty())
        importScript(path);
}

bool MainWindow::importScript(const QString &path)
{
    QList<Segment> imported;
    QString err;
    bool ok = false;
    ProjectData data;
    if (path.endsWith(QLatin1String(".srt"), Qt::CaseInsensitive)) {
        ok = ProjectIO::loadSrt(path, imported, err);
    } else {
        ok = ProjectIO::loadJson(path, data, err);
        imported = data.segments;
    }
    if (!ok) {
        QMessageBox::warning(this, tr("Importar guion"), err);
        return false;
    }
    rememberDir(QStringLiteral("project"), path);
    bool append = false;
    if (!m_segs.isEmpty()) {
        QMessageBox box(QMessageBox::Question, tr("Importar guion"),
                        tr("Ya hay %n frase(s) en el guion. ¿Qué hago con las %1 importadas?", nullptr,
                           static_cast<int>(m_segs.size()))
                            .arg(imported.size()),
                        QMessageBox::Cancel, this);
        QPushButton *replace = box.addButton(tr("Reemplazar"), QMessageBox::AcceptRole);
        QPushButton *add = box.addButton(tr("Agregar"), QMessageBox::AcceptRole);
        box.exec();
        if (box.clickedButton() == add)
            append = true;
        else if (box.clickedButton() != replace)
            return false;
    }
    pushUndo();
    assignIds(imported);
    if (append)
        m_segs += imported;
    else
        m_segs = imported;
    ProjectIO::sortSegments(m_segs);
    newSegmentMode();
    refreshAll();
    status(tr("Importadas %1 frases.").arg(imported.size()));
    return true;
}

void MainWindow::exportSrtDialog(const QString &lang)
{
    if (!savePendingText()) return;
    autoCommitPending();
    if (m_segs.isEmpty()) {
        status(tr("No hay frases para exportar."));
        return;
    }
    // nombre.es.srt: mpv, VLC y la mayoría de los reproductores lo cargan solos
    const QString suggested = m_videoPath.isEmpty()
                                  ? lastDir(QStringLiteral("project")) + QStringLiteral("/subtitulos.") + lang
                                        + QStringLiteral(".srt")
                                  : QFileInfo(m_videoPath).absolutePath() + QLatin1Char('/')
                                        + QFileInfo(m_videoPath).completeBaseName() + QLatin1Char('.') + lang
                                        + QStringLiteral(".srt");
    const QString path = QFileDialog::getSaveFileName(this, tr("Exportar subtítulos en %1").arg(Lang::name(lang).toLower()),
                                                      suggested, tr("SubRip (*.srt)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!ProjectIO::saveSrt(path, m_segs, ProjectIO::subtitleEnds(m_segs, m_timings, videoDurationMs()), lang,
                            m_srcLang, err))
        QMessageBox::critical(this, tr("Exportar subtítulos"), err);
    else
        status(tr("Subtítulos exportados: %1").arg(path));
}

void MainWindow::clearCacheDialog()
{
    const double mb = TtsService::cacheSizeBytes() / (1024.0 * 1024.0);
    if (QMessageBox::question(this, tr("Vaciar caché"),
                              tr("La caché de voces ocupa %1 MB en\n%2\n\n¿Borrarla? Las voces se regeneran "
                                 "cuando hagan falta.")
                                  .arg(mb, 0, 'f', 1)
                                  .arg(TtsService::cacheDir()))
        != QMessageBox::Yes)
        return;
    m_tts->cancelAll();
    stopNarration();
    m_narrPlayer->setSource(QUrl());
    TtsService::clearCache();
    m_timeline->clearWaveforms();
    refreshAll();
    status(tr("Caché de voces vaciada."));
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(
        this, tr("Atajos de teclado"),
        tr("<table cellspacing='4'>"
           "<tr><td><b>Espacio</b> / <b>Ctrl+Espacio</b></td><td>Reproducir / pausa</td></tr>"
           "<tr><td><b>Alt+← / Alt+→</b></td><td>−2 s / +2 s</td></tr>"
           "<tr><td><b>Alt+Shift+← / →</b></td><td>−0.1 s / +0.1 s</td></tr>"
           "<tr><td><b>F5</b></td><td>Marcar frase nueva en la posición actual</td></tr>"
           "<tr><td><b>Tab</b></td><td>Pasar del texto original a la traducción</td></tr>"
           "<tr><td><b>Ctrl+Enter</b></td><td>Agregar / actualizar frase</td></tr>"
           "<tr><td><b>Esc</b> (en el editor)</td><td>Volver a modo frase nueva</td></tr>"
           "<tr><td><b>F6</b></td><td>Inicio de la frase = posición actual</td></tr>"
           "<tr><td><b>Ctrl+[ / Ctrl+]</b></td><td>Mover inicio −0.1 s / +0.1 s</td></tr>"
           "<tr><td><b>Alt+↑ / Alt+↓</b></td><td>Frase anterior / siguiente</td></tr>"
           "<tr><td><b>Supr</b> (tabla) / <b>Ctrl+Supr</b></td><td>Borrar frase</td></tr>"
           "<tr><td><b>Ctrl+T</b></td><td>Traducir la frase del editor</td></tr>"
           "<tr><td><b>Ctrl+Shift+T</b></td><td>Traducir automáticamente las que faltan</td></tr>"
           "<tr><td><b>Ctrl+Shift+A</b></td><td>Traducir con IA externa (copiar y pegar)</td></tr>"
           "<tr><td><b>Ctrl+P</b></td><td>Probar voz del editor</td></tr>"
           "<tr><td><b>Ctrl+G</b></td><td>Generar todas las voces</td></tr>"
           "<tr><td><b>Ctrl+L</b></td><td>Escuchar narración al reproducir</td></tr>"
           "<tr><td><b>Ctrl+Z / Ctrl+Shift+Z</b></td><td>Deshacer / rehacer</td></tr>"
           "<tr><td><b>Ctrl+S</b></td><td>Guardar proyecto</td></tr>"
           "<tr><td><b>Ctrl+E</b></td><td>Exportar video narrado</td></tr>"
           "</table><p>En la línea de tiempo: clic para saltar, arrastrá un bloque para moverlo "
           "(Shift = sin imán), Ctrl+rueda para zoom, doble clic en la regla para ver todo.</p>"));
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("Acerca de Luvarek Video Narrator"),
                       tr("<h3>Luvarek Video Narrator %1</h3>"
                          "<p>Narración por voz sincronizada para grabaciones de pantalla, "
                          "sin micrófono y sin recomprimir el video. Guion en un idioma, voz y "
                          "subtítulos en otro.</p>"
                          "<p>Qt %2 · Essora Linux · GPL-3.0-or-later</p>")
                           .arg(QStringLiteral(LUVAREK_NARRATOR_VERSION), QString::fromLatin1(qVersion())));
}

// =====================================================================
//  Exportación
// =====================================================================

QStringList MainWindow::collectWarnings() const
{
    QStringList w;
    int missing = 0;
    for (int i = 0; i < m_segs.size(); ++i) {
        const SegmentTiming &t = m_timings.at(i);
        if (t.estimated && !t.missingText)
            ++missing;
        if (t.overlapMs > 0)
            w << tr("La frase #%1 pisa a la #%2 por %3%4")
                     .arg(i + 1)
                     .arg(i + 2)
                     .arg(MediaTools::formatSeconds(t.overlapMs), t.estimated ? tr(" (estimado)") : QString());
        if (t.pastEndMs > 0)
            w << tr("La frase #%1 se pasa del final del video por %2 (se corta)")
                     .arg(i + 1)
                     .arg(MediaTools::formatSeconds(t.pastEndMs));
    }
    if (missing > 0)
        w.prepend(tr("Faltan generar %1 voces: se generan ahora antes de mezclar.").arg(missing));
    return w;
}

void MainWindow::status(const QString &msg, int timeoutMs)
{
    statusBar()->showMessage(msg, timeoutMs);
}

// Si se narra una traducción, todas las frases tienen que estar traducidas.
bool MainWindow::checkTranslationsForExport()
{
    QStringList missing;
    for (int i = 0; i < m_segs.size(); ++i)
        if (narrText(m_segs.at(i)).isEmpty())
            missing << QStringLiteral("#%1").arg(i + 1);
    if (missing.isEmpty())
        return true;
    QMessageBox box(QMessageBox::Warning, tr("Faltan traducciones"),
                    tr("La voz está en %1 y %n frase(s) no tienen traducción: %2", nullptr,
                       static_cast<int>(missing.size()))
                        .arg(Lang::name(m_narrLang).toLower(), missing.mid(0, 12).join(QStringLiteral(", "))),
                    QMessageBox::Cancel, this);
    QPushButton *auto_ = m_trCfg.automatic() ? box.addButton(tr("Traducir ahora"), QMessageBox::AcceptRole) : nullptr;
    QPushButton *ai = box.addButton(tr("Traducir con IA externa…"), QMessageBox::ActionRole);
    box.exec();
    if (auto_ && box.clickedButton() == auto_)
        translateMissing();
    else if (box.clickedButton() == ai)
        openAiTranslate();
    return false;
}

void MainWindow::exportVideo()
{
    if (!savePendingText()) return;
    autoCommitPending();
    if (m_exportStage != ExportStage::None)
        return;
    if (m_videoPath.isEmpty() || m_segs.isEmpty()) {
        QMessageBox::warning(this, tr("Faltan datos"), tr("Abrí un video y agregá al menos una frase de narración."));
        return;
    }
    if (!checkTranslationsForExport())
        return;
    QString hint;
    if (!TtsService::engineAvailable(currentTts().engine, &hint)) {
        QMessageBox::warning(this, tr("Motor de voz"), hint);
        return;
    }
    m_player->pause();
    bool hasTr = false;
    for (const Segment &s : m_segs)
        if (!s.tr.value(m_targetLang).isEmpty())
            hasTr = true;
    ExportDialog dlg(m_videoPath, m_videoInfo.videoCodec, m_videoInfo.hasAudio, collectWarnings(), voiceSummary(),
                     m_narrLang, Lang::name(m_srcLang), hasTr ? Lang::name(m_targetLang) : QString(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_exportOpt = dlg.options();
    m_exportOpt.audioOnly = false;
    m_previewMode = m_exportOpt.audioMode;
    m_previewOrigVol = m_exportOpt.originalVolumePct;
    rememberDir(QStringLiteral("export"), m_exportOpt.outputPath);
    ensureClipsThenRender();
}

void MainWindow::exportAudioOnly()
{
    if (!savePendingText()) return;
    autoCommitPending();
    if (m_exportStage != ExportStage::None)
        return;
    if (m_segs.isEmpty()) {
        status(tr("No hay frases para exportar."));
        return;
    }
    if (!checkTranslationsForExport())
        return;
    QString hint;
    if (!TtsService::engineAvailable(currentTts().engine, &hint)) {
        QMessageBox::warning(this, tr("Motor de voz"), hint);
        return;
    }
    const QString base = m_videoPath.isEmpty()
                             ? lastDir(QStringLiteral("export")) + QStringLiteral("/narracion-") + m_narrLang
                             : QFileInfo(m_videoPath).absolutePath() + QLatin1Char('/')
                                   + QFileInfo(m_videoPath).completeBaseName() + QStringLiteral("-narracion-")
                                   + m_narrLang;
    QString path = QFileDialog::getSaveFileName(this, tr("Exportar pista de narración"), base + QStringLiteral(".m4a"),
                                                tr("AAC (*.m4a);;WAV (*.wav);;FLAC (*.flac);;MP3 (*.mp3)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".m4a");
    m_exportOpt = ExportOptions{};
    m_exportOpt.outputPath = path;
    m_exportOpt.audioOnly = true;
    m_exportOpt.audioMode = ExportOptions::Replace;
    m_exportOpt.narrationVolumePct = QSettings(QStringLiteral("essora"), QStringLiteral("luvarek-narrator")).value(QStringLiteral("export/narrVol"), 100).toInt();
    rememberDir(QStringLiteral("export"), path);
    ensureClipsThenRender();
}

void MainWindow::ensureClipsThenRender()
{
    const TtsSettings s = currentTts();
    m_progress = new QProgressDialog(this);
    m_progress->setWindowTitle(tr("Exportando"));
    m_progress->setWindowModality(Qt::WindowModal);
    m_progress->setMinimumDuration(0);
    m_progress->setAutoClose(false);
    m_progress->setAutoReset(false);
    m_progress->setMinimumWidth(420);
    connect(m_progress, &QProgressDialog::canceled, this, [this]() {
        if (m_exportStage == ExportStage::Synth)
            m_tts->cancelAll();
        else if (m_exportStage == ExportStage::Render)
            m_renderer->cancel();
    });

    int missing = 0;
    for (const QString &text : std::as_const(m_narrTexts))
        if (TtsService::cachedDurationMs(s, text) <= 0)
            ++missing;

    if (missing == 0 && !m_tts->isBusy()) {
        startRender();
        return;
    }
    m_exportStage = ExportStage::Synth;
    m_progress->setLabelText(tr("Generando voces…"));
    m_progress->setRange(0, missing);
    m_progress->setValue(0);
    m_progress->show();
    for (const QString &text : std::as_const(m_narrTexts))
        if (TtsService::cachedDurationMs(s, text) <= 0)
            m_tts->enqueue(s, text);
}

void MainWindow::startRender()
{
    refreshAll();
    const TtsSettings s = currentTts();

    // Verificación final con duraciones reales
    QStringList problems;
    QList<PlacedClip> clips;
    for (int i = 0; i < m_segs.size(); ++i) {
        const SegmentTiming &t = m_timings.at(i);
        const QString path = TtsService::clipPath(s, m_narrTexts.at(i));
        if (t.missingText || t.estimated || !QFileInfo::exists(path)) {
            finishExportUi();
            QMessageBox::critical(this, tr("Exportar"), tr("Falta la voz de la frase #%1.").arg(i + 1));
            return;
        }
        if (t.overlapMs > 0)
            problems << tr("#%1 pisa a la #%2 por %3").arg(i + 1).arg(i + 2).arg(MediaTools::formatSeconds(t.overlapMs));
        if (t.pastEndMs > 0 && !m_exportOpt.audioOnly)
            problems << tr("#%1 se corta al final del video (%2)").arg(i + 1).arg(MediaTools::formatSeconds(t.pastEndMs));
        clips.append(PlacedClip{m_segs.at(i).startMs, path, t.tempo});
    }
    if (!problems.isEmpty()) {
        if (m_progress)
            m_progress->hide();
        const auto r = QMessageBox::warning(
            this, tr("Frases que se pisan"),
            tr("Con las duraciones reales de las voces:\n\n• %1\n\nSi seguís, esas voces se van a superponer o "
               "cortar. ¿Exportar igual?")
                .arg(problems.mid(0, 10).join(QStringLiteral("\n• "))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (r != QMessageBox::Yes) {
            finishExportUi();
            return;
        }
        if (m_progress)
            m_progress->show();
    }

    qint64 totalMs = videoDurationMs();
    if (m_exportOpt.audioOnly || totalMs <= 0) {
        qint64 lastEnd = 0;
        for (const SegmentTiming &t : std::as_const(m_timings))
            lastEnd = std::max(lastEnd, t.endMs);
        if (totalMs <= 0)
            totalMs = lastEnd + 500;
    }

    // Subtítulos: tiempos de la voz, texto en el/los idioma(s) elegido(s)
    QList<SubtitleTrack> subs;
    delete m_exportTmp;
    m_exportTmp = nullptr;
    if (!m_exportOpt.audioOnly && m_exportOpt.subtitleMode > 0) {
        m_exportTmp = new QTemporaryDir();
        QStringList langs;
        if (m_exportOpt.subtitleMode == 1 || m_exportOpt.subtitleMode == 3)
            langs << m_srcLang;
        if (m_exportOpt.subtitleMode == 2 || m_exportOpt.subtitleMode == 3)
            langs << m_targetLang;
        const QList<qint64> ends = ProjectIO::subtitleEnds(m_segs, m_timings, videoDurationMs());
        for (const QString &lang : langs) {
            SubtitleTrack tr;
            tr.path = m_exportTmp->filePath(QStringLiteral("subs-%1.srt").arg(lang));
            tr.iso3 = Lang::iso3(lang);
            tr.title = Lang::name(lang);
            tr.isDefault = subs.isEmpty();
            QString err;
            if (ProjectIO::saveSrt(tr.path, m_segs, ends, lang, m_srcLang, err))
                subs << tr;
        }
    }

    m_exportOpt.audioLangIso3 = Lang::iso3(m_narrLang);
    m_exportStage = ExportStage::Render;
    if (m_progress) {
        m_progress->setRange(0, 100);
        m_progress->setValue(0);
        m_progress->show();
    }
    QString err;
    const QString video = m_exportOpt.audioOnly ? QString() : m_videoPath;
    if (!m_renderer->start(video, m_videoInfo.hasAudio, totalMs, clips, m_exportOpt, subs, err)) {
        finishExportUi();
        QMessageBox::critical(this, tr("Exportar"), err);
    }
}

void MainWindow::finishExportUi()
{
    m_exportStage = ExportStage::None;
    if (m_progress) {
        m_progress->disconnect(this);
        m_progress->close();
        m_progress->deleteLater();
    }
}

// =====================================================================
//  Eventos
// =====================================================================

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    if (!m_splitter) return;
    const Qt::Orientation desired = e->size().width() < 680 ? Qt::Vertical : Qt::Horizontal;
    if (m_splitter->orientation() != desired) {
        m_splitter->setOrientation(desired);
        m_splitter->setSizes({3,2});
    }
}

void MainWindow::pausePreview()
{
    m_previewKey.clear();
    if (m_player) m_player->pause();
    stopNarration();
    if (m_narrPlayer) m_narrPlayer->stop();
    m_previewPlaying = false;
    m_btnPreview->setText(tr("Probar voz"));
}

void MainWindow::openRecording(const QString &path)
{
    if (m_exportStage != ExportStage::None) return;
    if (!maybeSave()) return;
    // Validate first, so a bad recording cannot discard the previous project.
    const auto info = MediaTools::probe(path);
    if (!info.ok || !info.hasVideo) { openPath(path); return; }
    m_modified = false;
    newProject();
    openPath(path);
}

bool MainWindow::openPath(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) {
        QMessageBox::warning(this, tr("Abrir"), tr("No existe el archivo:\n%1").arg(path));
        return false;
    }
    const QString ext = fi.suffix().toLower();
    if (ext == QLatin1String("json"))
        return loadProject(fi.absoluteFilePath());
    if (ext == QLatin1String("srt"))
        return importScript(fi.absoluteFilePath());
    return loadVideo(fi.absoluteFilePath());
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e)
{
    const auto urls = e->mimeData()->urls();
    for (const QUrl &u : urls) {
        if (u.isLocalFile()) {
            openPath(u.toLocalFile());
            e->acceptProposedAction();
            return;
        }
    }
}

bool MainWindow::eventFilter(QObject *obj, QEvent *e)
{
    if (e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if ((obj == m_editor || obj == m_trEditor) && ke->key() == Qt::Key_Escape) {
            captureNew();
            return true;
        }
        if (ke->key() == Qt::Key_Space && ke->modifiers() == Qt::NoModifier && isActiveWindow()
            && isVisible() && (isWindow() || isAncestorOf(QApplication::focusWidget()))
            && !isTextEntry(QApplication::focusWidget()) && QApplication::activeModalWidget() == nullptr) {
            togglePlay();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, e);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_exportStage != ExportStage::None) {
        if (QMessageBox::question(this, tr("Exportación en curso"), tr("Hay una exportación en curso. ¿Cancelarla y salir?"))
            != QMessageBox::Yes) {
            e->ignore();
            return;
        }
        m_tts->cancelAll();
        m_renderer->cancel();
    }
    if (!maybeSave()) {
        e->ignore();
        return;
    }
    pausePreview();
    saveSettings();
    m_tts->cancelAll();
    m_translator->cancel();
    e->accept();
}
