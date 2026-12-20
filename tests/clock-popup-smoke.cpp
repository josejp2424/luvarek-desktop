// SPDX-License-Identifier: GPL-3.0-or-later
// The clock popup opens next to the clock, inside the screen, and shows news.
#include "clockpopup.hpp"
#include "notificationlist.hpp"
#include "notifypopup.hpp"
#include <QApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QComboBox>
#include <QCryptographicHash>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <iostream>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
using luvarek::ClockPopup;
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QRect screen(0, 0, 1280, 800);
    const QSize s(390, 450);
    // Bottom panel, clock at the right end: above the clock, right edges aligned.
    QRect r = ClockPopup::placement(s, QRect(1200, 762, 70, 38), false, screen);
    CHECK(r.right() == 1269 && r.bottom() == 762 - 1 - 4 + 0 && r.size() == s);
    // Top panel: below the clock.
    r = ClockPopup::placement(s, QRect(1200, 0, 70, 38), true, screen);
    CHECK(r.top() == 38 + 4 && r.right() == 1269);
    // Clock near the left edge: kept inside the screen.
    r = ClockPopup::placement(s, QRect(10, 762, 70, 38), false, screen);
    CHECK(r.left() == 4);
    // Second monitor to the right: stays on that monitor.
    r = ClockPopup::placement(s, QRect(2500, 1042, 70, 38), false, QRect(1280, 0, 1300, 1080));
    CHECK(r.right() <= 2579 && r.left() >= 1280 && r.bottom() < 1042);

    ClockPopup popup;
    popup.setNews(true, "es_AR");
    // dev31: the name in the news header is the user's (another distribution puts its own).
    CHECK(popup.newsHeader() == "LUVAREK  /  NEWS");
    popup.setNewsName("  Pop   OS ");
    CHECK(popup.newsHeader() == "POP OS  /  NEWS");
    {
        bool shown = false;
        for (auto *l : popup.findChildren<QLabel *>())
            shown |= l->text() == "POP OS  /  NEWS";
        CHECK(shown);
    }
    popup.setNewsName("");
    CHECK(popup.newsHeader() == "NEWS");
    popup.setNewsName("Luvarek");
    const QRect clock(1100, 700, 70, 38);
    popup.showAt(clock, false);
    CHECK(popup.isVisible());
    CHECK(popup.newsCount() == 5); // LUVAREK_NEWS_FEED_FILE = tests/data/news/sample.xml
    CHECK(popup.geometry().bottom() < clock.top());
    CHECK(popup.geometry().right() == clock.right() ||
          popup.geometry().right() == popup.screen()->geometry().right() - 4);
    const int withNews = popup.height();
    popup.hide();
    CHECK(popup.justClosed());
    popup.setNews(false, "auto");
    popup.showAt(clock, false);
    CHECK(popup.height() < withNews); // calendar only
    popup.hide();

    // Multiple custom feeds, seeded offline to exercise source changes without HTTP.
    const QList<luvarek::RssFeed> feeds{{"Essora News", "https://www.essora.org/blog/rss.xml"},
                                        {"Other", "https://example.org/rss.xml"}};
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/luvarek/news/";
    QDir().mkpath(dir);
    for (int i = 0; i < feeds.size(); ++i) {
        QFile cache(dir + "rss-" + QString::fromLatin1(QCryptographicHash::hash(feeds[i].url.toUtf8(), QCryptographicHash::Sha256).toHex()) + ".xml");
        CHECK(cache.open(QIODevice::WriteOnly));
        const auto item = QByteArray("<item><title>RSS headline</title><link>https://example.org/</link></item>");
        cache.write("<rss><channel>" + item.repeated(i+1) + "</channel></rss>");
    }
    auto *selector = popup.findChild<QComboBox *>("calendarNewsSource");
    CHECK(selector);
    popup.setNewsSources(true, "es_AR", false, feeds);
    CHECK(selector->count() == 1 && selector->isHidden());
    popup.setNewsSources(true, "es_AR", true, feeds);
    CHECK(selector->count() == 3);
    selector->setCurrentIndex(1);
    CHECK(popup.newsCount() == 1);
    selector->setCurrentIndex(2);
    CHECK(popup.newsCount() == 2);
    popup.setNewsSources(false, "es_AR", true, feeds);
    CHECK(selector->count() == 2 && popup.newsCount() == 2);
    popup.setNewsSources(false, "es_AR", false, feeds);
    CHECK(selector->count() == 0 && popup.newsCount() == 0);

    // dev29: notifications inside the popup; no service here, so it says so.
    auto *list = popup.notificationList();
    CHECK(list && list->isVisibleTo(&popup));
    QJsonArray entries;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (int i = 0; i < 6; ++i)
        entries.append(QJsonObject{{"id", i},
                                   {"app", "Prueba"},
                                   {"summary", QStringLiteral("Aviso %1").arg(i)},
                                   {"body", "Texto"},
                                   {"time", double(now - i * 120)},
                                   {"urgency", 1}});
    list->setEntries(entries, false, "07:00");
    int summaries = 0;
    bool schedule = false, more = false;
    for (auto *l : list->findChildren<QLabel *>())
    {
        summaries += l->text().startsWith("Aviso ");
        schedule |= l->text().contains("07:00");
    }
    for (auto *b : list->findChildren<QToolButton *>())
        more |= b->text().contains("6");
    QApplication::processEvents(); // old rows go with deleteLater
    CHECK(summaries == luvarek::NotificationList::Shown && schedule && more);
    // Short screens: the popup asks for fewer rows; "See all" stays.
    list->setMaxShown(2);
    QApplication::processEvents();
    summaries = 0;
    for (auto *l : list->findChildren<QLabel *>())
        summaries += l->isVisibleTo(list) && l->text().startsWith("Aviso ");
    more = false;
    for (auto *b : list->findChildren<QToolButton *>())
        more |= b->text().contains("6");
    CHECK(summaries == 2 && more);
    list->setMaxShown(99);
    CHECK(list->maxShown() == luvarek::NotificationList::Shown);
    // The schedule itself, crossing midnight and not.
    luvarek::NotifySettings n;
    n.scheduled = true;
    n.quietFrom = QTime(22, 0);
    n.quietTo = QTime(7, 0);
    CHECK(n.inSchedule(QTime(23, 30)) && n.inSchedule(QTime(6, 59)) && !n.inSchedule(QTime(7, 0)) &&
          !n.inSchedule(QTime(12, 0)));
    n.quietFrom = QTime(13, 0);
    n.quietTo = QTime(15, 0);
    CHECK(n.inSchedule(QTime(14, 0)) && !n.inSchedule(QTime(16, 0)));
    n.scheduled = false;
    CHECK(!n.quiet(QTime(14, 0)));
    n.doNotDisturb = true;
    CHECK(n.quiet(QTime(9, 0)));
    std::cout << "PASS: clock popup placement and news\n";
    return 0;
}
