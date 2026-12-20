// SPDX-License-Identifier: GPL-3.0-or-later
// Offline tests of RSS parsing and feed selection.
#include "news.hpp"
#include "rsssettings.hpp"
using namespace luvarek::news;
#include <QFile>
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
static QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const QString dir = argv[1];
    const auto r = parseFeed(read(dir + "/sample.xml"));
    CHECK(r.error.isEmpty());
    CHECK(r.items.size() == 5); // the blank title is skipped
    // " - Source" suffix removed, source kept apart, date parsed.
    CHECK(r.items[0].title == "El Gobierno anunció cambios en el transporte público");
    CHECK(r.items[0].source == "Diario Ejemplo");
    CHECK(r.items[0].published == QDateTime(QDate(2026, 11, 25), QTime(21, 14), Qt::UTC));
    CHECK(r.items[0].link == "https://news.google.com/rss/articles/CBMiAAA?oc=5");
    // CDATA and entities.
    CHECK(parseFeed("<rss><channel><item><title>a</title><pubDate>Tue, 24 Nov 2026 10:00:00 "
                    "-0300</pubDate></item></channel></rss>")
              .items[0]
              .published == QDateTime(QDate(2026, 11, 24), QTime(13, 0), Qt::UTC));
    CHECK(r.items[1].title == "Ciencia & tecnología: nuevo satélite argentino en órbita");
    // No suffix to strip; an unsafe link is dropped; a bad date is invalid, not "now".
    CHECK(r.items[2].title == "Un título sin fuente al final");
    CHECK(r.items[2].link.isEmpty());
    CHECK(!r.items[2].published.isValid());
    CHECK(r.items[3].link.isEmpty()); // file:///etc/passwd
    // A title that is only the source is not reduced to nothing.
    CHECK(r.items[4].title == "Fuente");
    CHECK(r.items[4].link.startsWith("http://"));
    CHECK(parseFeed(read(dir + "/sample.xml"), 2).items.size() == 2);
    // External entities are never resolved.
    const auto xxe = parseFeed(read(dir + "/xxe.xml"));
    for (const auto &it : xxe.items)
        CHECK(!it.title.contains(QString::fromUtf8(read("/etc/hostname")).trimmed()) ||
              read("/etc/hostname").trimmed().isEmpty());
    CHECK(!parseFeed(read(dir + "/html.html")).error.isEmpty());
    CHECK(!parseFeed(QByteArray()).error.isEmpty());
    // Custom RSS settings and summary, no network.
    using namespace luvarek;
    const auto defaults = defaultRssFeeds();
    CHECK(defaults.size() == 1 && defaults[0].url == "https://www.essora.org/blog/rss.xml");
    CHECK(decodeRssFeeds(encodeRssFeeds(defaults)) == defaults);
    CHECK(decodeRssFeeds(encodeRssFeeds({})).isEmpty());
    CHECK(validRssUrl("file:///etc/passwd").isEmpty());
    CHECK(validRssUrl("https://user:secret@example.org/rss").isEmpty());
    CHECK(cleanRssFeeds({{"One", "https://example.org/rss"}, {"Duplicate", "https://example.org/rss#top"}, {"Bad", "javascript:alert(1)"}}).size() == 1);
    const auto custom = parseFeed("<rss version='2.0'><channel><item><title>Essora</title><description>Release news</description><link>https://essora.org/</link></item></channel></rss>");
    CHECK(custom.error.isEmpty() && custom.items[0].description == "Release news");
    // Feed selection.
    CHECK(normalizeLocale("es_AR.UTF-8") == "es_AR");
    CHECK(normalizeLocale("pt-BR@euro") == "pt_BR");
    CHECK(normalizeLocale("C") == "en_US");
    CHECK(feedUrlForLocale("es_AR.UTF-8").contains("gl=AR"));
    CHECK(feedUrlForLocale("es_BO").contains("gl=BO"));
    CHECK(feedUrlForLocale("de_LU").contains("gl=DE")); // same language
    CHECK(feedUrlForLocale("xx_YY").contains("gl=US")); // fallback
    CHECK(hasFeed("es_UY") && !hasFeed("es_ZZ"));
    CHECK(feedLocales().size() == 105);
    std::cout << "PASS: feed parsing and selection\n";
    return 0;
}
