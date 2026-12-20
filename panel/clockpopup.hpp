// SPDX-License-Identifier: GPL-3.0-or-later
// The panel clock's popup: calendar and Google News headlines. Ported from Google
// News · Essora 3.0.0 by josejp2424 (Essora Project) into the panel.
#pragma once
#include "news.hpp"
#include "rsssettings.hpp"
#include <QDate>
#include <QElapsedTimer>
#include <QFrame>
#include <QLocale>
#include <QPointer>
#include <QTimer>

class QLabel;
class QComboBox;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QToolButton;
class QScreen;

namespace luvarek
{
// Month grid: weeks start on the locale's first day, neighbouring months are
// dimmed, today is filled with the theme's accent (QPalette::Highlight).
class CalendarView : public QWidget
{
    Q_OBJECT
  public:
    explicit CalendarView(QWidget *parent = nullptr);
    void setMonth(int year, int month);
    void setCalendarLocale(const QLocale &locale);
    int year() const
    {
        return shownYear;
    }
    int month() const
    {
        return shownMonth;
    }
    QDate firstCell() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }
  signals:
    void monthStep(int delta);

  protected:
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *) override;

  private:
    int shownYear = 2000, shownMonth = 1;
    QLocale calendarLocale;
};

class ClockPopup : public QFrame
{
    Q_OBJECT
  public:
    explicit ClockPopup(QWidget *parent = nullptr);
    // News on/off and region ("auto" or a locale such as es_AR).
    void setNews(bool enabled, const QString &region);
    // dev31: "Pop" shows "POP / NEWS"; empty shows "NEWS".
    void setNewsName(const QString &name);
    void setRssFeeds(bool enabled, const QList<RssFeed> &feeds);
    void setNewsSources(bool google, const QString &region, bool rss, const QList<RssFeed> &feeds);
    QString newsHeader() const;
    // Opens next to the clock: above it for a bottom panel, below for a top one,
    // right edges aligned, kept inside the clock's screen.
    void showAt(const QRect &clockGlobal, bool panelOnTop);
    static QRect placement(const QSize &size, const QRect &clockGlobal, bool panelOnTop,
                           const QRect &screen);
    // True right after the popup closed because the clock itself was pressed, so
    // that the same click does not reopen it.
    bool justClosed() const;
    int newsCount() const
    {
        return int(items.size());
    }

  protected:
    void hideEvent(QHideEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    // dev29: where it was opened, so a later growth (fonts polished, news status, a new
    // notification) is placed again instead of running under the panel.
    void fit();
    QRect anchorClock;
    bool anchorTop = false, fitQueued = false;
    int lang() const;
    QString t(int key) const;
    QString effectiveRegion() const;
    QString cachePath() const;
    void buildUi();
    void applyTexts();
    void updateCalendar();
    void stepMonth(int delta);
    void goToday();
    void updateNews();
    void syncSources();
    void selectSource();
    bool hasNews() const;
    bool customSource() const;
    void cancelRequest();
    void stepNews(int delta);
    void openNews();
    void refresh();
    void finished(QNetworkReply *reply);
    bool loadCache();
    QColor brandColor() const;

    bool newsEnabled = true;
    bool rssEnabled = false;
    QList<RssFeed> rssFeeds;
    QString activeSource; // google:<locale> or the selected RSS URL
    QComboBox *sourceSelector = nullptr;
    QString region = "auto";
    QString feedFile; // tests: LUVAREK_NEWS_FEED_FILE instead of the network
    QList<news::NewsItem> items;
    int index = 0;
    QDateTime fetched; // last successful download (or cache file time)
    QNetworkAccessManager *network = nullptr;
    QPointer<QNetworkReply> reply;
    QTimer autoRefresh;
    QElapsedTimer closedAt;

    QWidget *newsFrame = nullptr, *accentBar = nullptr;
    QString newsName = QStringLiteral("Luvarek");
    QLabel *brand = nullptr, *subtitle = nullptr, *monthLabel = nullptr, *headline = nullptr,
           *meta = nullptr, *status = nullptr, *counter = nullptr, *summary = nullptr;
    CalendarView *calendar = nullptr;
    QToolButton *refreshButton = nullptr, *settingsButton = nullptr, *prevMonth = nullptr,
                *nextMonth = nullptr, *prevNews = nullptr, *nextNews = nullptr,
                *openButton = nullptr;
    QPushButton *todayButton = nullptr;
    class NotificationList *notifications = nullptr; // dev29

  public:
    NotificationList *notificationList() const
    {
        return notifications;
    }
};
} // namespace luvarek
