// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — ventana principal
#pragma once

#include "MediaTools.h"
#include "Project.h"
#include "Renderer.h"
#include "Translator.h"

#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QPointer>

class QAction;
class QActionGroup;
class QAudioOutput;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QMediaPlayer;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QProgressDialog;
class QPushButton;
class QStackedWidget;
class QSplitter;
class QTableWidget;
class QTableWidgetItem;
class QTemporaryDir;
class QTimer;
class QToolButton;
class QVideoWidget;
class TimelineWidget;
class TtsService;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Abre un video, un proyecto .json o un guion .srt según la extensión.
    bool openPath(const QString &path);
    void openRecording(const QString &path);
    void pausePreview();

protected:
    void closeEvent(QCloseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *e) override;

private:
    // --- construcción -----------------------------------------------------
    void buildUi();
    void buildMenus();
    void loadSettings();
    void saveSettings();

    // --- video ------------------------------------------------------------
    void openVideoDialog();
    bool loadVideo(const QString &path);
    void togglePlay();
    void seekTo(qint64 ms);
    void seekRelative(qint64 deltaMs);
    void onTick();
    qint64 videoDurationMs() const;

    // --- idiomas ----------------------------------------------------------
    bool narratingTranslation() const { return m_narrLang != m_srcLang; }
    QString narrText(const Segment &s) const { return s.textIn(m_narrLang, m_srcLang); }
    void onNarrLangChanged();
    void setTargetLang(const QString &code);
    void updateLangLabels();

    // --- voz --------------------------------------------------------------
    TtsSettings currentTts() const;
    TtsSettings ttsForLang(const QString &lang) const;
    void applyTts(const TtsSettings &s);
    void fillVoices();
    void onEngineChanged();
    void onTtsParamsChanged();
    void updateEngineHint();
    void onVoiceToolClicked();
    void generateAll();
    void previewEditorVoice();
    void playClip(const QString &path);
    QString voiceSummary() const;

    // --- traducción -------------------------------------------------------
    QList<TranslationItem> translationItems(bool onlyMissing) const;
    void translateCurrent();
    void translateMissing();
    void requestTranslation(const QList<int> &ids, bool interactive);
    void onTranslated(const QMap<int, QString> &results, const QString &error);
    void openAiTranslate();
    void openTranslatorSettings();
    void clearTranslations();

    // --- narración sincronizada al reproducir -------------------------------
    void syncNarration(bool force);
    void stopNarration();
    void applyVideoVolume(bool speaking);

    // --- guion ------------------------------------------------------------
    int indexOfId(int id) const;
    void captureNew();
    bool savePendingText();
    void applyStartTime();
    void commitEditor();
    bool autoCommitPending();
    void deleteSelected();
    void setSelectedStartToPlayhead();
    void nudgeSelected(qint64 deltaMs);
    void selectSegment(int id, bool seek);
    void selectAdjacent(int delta);
    void newSegmentMode();
    void onTableSelectionChanged();
    void onTableItemChanged(QTableWidgetItem *item);
    void onTimelineMoved(int id, qint64 newStart);
    void refreshAll();
    void refreshTable();
    void updateEditorLabel();
    void pushUndo();
    void undo();
    void redo();
    void assignIds(QList<Segment> &segs);

    // --- proyecto ---------------------------------------------------------
    void newProject();
    void openProjectDialog();
    bool loadProject(const QString &path);
    bool saveProject();
    bool saveProjectAs();
    bool writeProject(const QString &path);
    void importScriptDialog();
    bool importScript(const QString &path);
    void exportSrtDialog(const QString &lang);
    bool maybeSave();
    void setModified(bool m);
    void updateTitle();
    void clearCacheDialog();
    void showShortcuts();
    void showAbout();

    // --- exportación ------------------------------------------------------
    void exportVideo();
    void exportAudioOnly();
    bool checkTranslationsForExport();
    void ensureClipsThenRender();
    void startRender();
    void finishExportUi();
    QStringList collectWarnings() const;
    void status(const QString &msg, int timeoutMs = 6000);

    // --- estado -----------------------------------------------------------
    QList<Segment> m_segs;
    QStringList m_narrTexts;
    QList<qint64> m_clipMs;
    QList<SegmentTiming> m_timings;
    int m_nextId = 1;
    int m_editId = -1;     // -1 = escribiendo un segmento nuevo
    qint64 m_markMs = 0;
    QList<QList<Segment>> m_undo;
    QList<QList<Segment>> m_redo;

    QString m_srcLang = QStringLiteral("es");
    QString m_narrLang = QStringLiteral("es");
    QString m_targetLang = QStringLiteral("en");
    QMap<QString, TtsSettings> m_voices;

    QString m_videoPath;
    MediaTools::ProbeInfo m_videoInfo;
    QString m_projectPath;
    bool m_modified = false;
    bool m_refreshing = false;

    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOut = nullptr;
    QVideoWidget *m_videoWidget = nullptr;
    QMediaPlayer *m_narrPlayer = nullptr;
    QAudioOutput *m_narrOut = nullptr;
    QTimer *m_tick = nullptr;

    QString m_narrKey;
    qint64 m_narrStartMs = 0;
    double m_narrTempo = 1.0;
    bool m_narrPendingSeek = false;
    bool m_previewPlaying = false;
    QString m_previewKey;
    QString m_previewPath;
    int m_previewMode = ExportOptions::Duck;
    int m_previewOrigVol = 70;

    TtsService *m_tts = nullptr;
    Renderer *m_renderer = nullptr;
    Translator *m_translator = nullptr;
    TranslatorConfig m_trCfg;
    struct TrRequest {
        int id = -1;        // -2 = texto del editor todavía no agregado
        QString source;     // texto original al momento de pedir la traducción
    };
    QMap<int, TrRequest> m_trRequest; // número → pedido
    QString m_trRequestLang;
    QList<int> m_trQueue;             // ids esperando a que termine la traducción en curso
    bool m_trInteractive = false;
    QPointer<QProgressDialog> m_trProgress;

    QPointer<QProgressDialog> m_progress;
    enum class ExportStage { None, Synth, Render } m_exportStage = ExportStage::None;
    ExportOptions m_exportOpt;
    QTemporaryDir *m_exportTmp = nullptr;

    // --- widgets ----------------------------------------------------------
    QSplitter *m_splitter = nullptr;
    QStackedWidget *m_videoStack = nullptr;
    TimelineWidget *m_timeline = nullptr;
    QLabel *m_lblTime = nullptr;
    QToolButton *m_btnPlay = nullptr;
    QComboBox *m_narrCombo = nullptr;
    QComboBox *m_engine = nullptr;
    QComboBox *m_voice = nullptr;
    QToolButton *m_voiceTool = nullptr;
    QDoubleSpinBox *m_rate = nullptr;
    QCheckBox *m_autoFit = nullptr;
    QDoubleSpinBox *m_maxTempo = nullptr;
    QLabel *m_hint = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_editLabel = nullptr;
    QLineEdit *m_startEdit = nullptr;
    QLabel *m_srcLabel = nullptr;
    QLabel *m_trLabel = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    QPlainTextEdit *m_trEditor = nullptr;
    QToolButton *m_btnTranslateOne = nullptr;
    QPushButton *m_btnCommit = nullptr;
    QPushButton *m_btnPreview = nullptr;
    QLabel *m_summary = nullptr;
    QProgressBar *m_genBar = nullptr;
    QToolButton *m_genCancel = nullptr;

    QAction *m_actNarr = nullptr;
    QAction *m_actAutoGen = nullptr;
    QAction *m_actResume = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actRedo = nullptr;
    QAction *m_actSrtSrc = nullptr;
    QAction *m_actSrtTr = nullptr;
    QAction *m_actAiTranslate = nullptr;
    QAction *m_actTranslateMissing = nullptr;
    QAction *m_actClearTr = nullptr;
    QMenu *m_targetMenu = nullptr;
    QActionGroup *m_targetGroup = nullptr;
    QStringList m_piperDirs;
    QStringList m_edgeVoices;
};
