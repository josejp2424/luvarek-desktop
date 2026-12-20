// SPDX-License-Identifier: GPL-3.0-or-later
// From Google News · Essora 3.0.0 by josejp2424 (Essora Project).
#include "news.hpp"
#include "newsfeeds.hpp"
#include <QUrl>
#include <QXmlStreamReader>

namespace luvarek::news
{

namespace
{
QString cleanTitle(QString title, const QString &source)
{
    title = title.simplified();
    // Google News titles end with " - <publisher>", which the window already shows
    // on its own line.
    if (!source.isEmpty())
    {
        const QString suffix = QStringLiteral(" - ") + source;
        if (title.endsWith(suffix) && title.size() > suffix.size())
            title.chop(suffix.size());
    }
    return title.trimmed();
}
QString safeLink(const QString &text)
{
    const QUrl url(text.trimmed(), QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    // A feed is untrusted input: never hand file:, javascript: or custom schemes
    // to the desktop's URL handler.
    if (url.isValid() && !url.host().isEmpty() && (scheme == "https" || scheme == "http"))
        return url.toString(QUrl::FullyEncoded);
    return {};
}
// RFC 822/2822 date. Google News writes the zone as "GMT", which QDateTime's
// RFC2822 parser rejects before Qt 6.6 or so; obsolete zone names are mapped to
// numeric offsets first.
QDateTime parseDate(QString text)
{
    text = text.simplified();
    static const std::pair<const char *, const char *> zones[] = {
        {" GMT", " +0000"}, {" UTC", " +0000"}, {" UT", " +0000"},  {" Z", " +0000"},
        {" EST", " -0500"}, {" EDT", " -0400"}, {" CST", " -0600"}, {" CDT", " -0500"},
        {" MST", " -0700"}, {" MDT", " -0600"}, {" PST", " -0800"}, {" PDT", " -0700"}};
    for (const auto &[name, offset] : zones)
        if (text.endsWith(QLatin1String(name)))
        {
            text.chop(int(qstrlen(name)));
            text += QLatin1String(offset);
            break;
        }
    return QDateTime::fromString(text, Qt::RFC2822Date);
}
} // namespace

FeedResult parseFeed(const QByteArray &data, int maxItems)
{
    FeedResult result;
    QXmlStreamReader xml(data);
    bool inItem = false, sawChannel = false;
    NewsItem item;
    while (!xml.atEnd() && result.items.size() < maxItems)
    {
        xml.readNext();
        if (xml.isStartElement())
        {
            const auto name = xml.name();
            if (name == QLatin1String("channel"))
                sawChannel = true;
            else if (name == QLatin1String("item"))
            {
                inItem = true;
                item = {};
            }
            else if (inItem && name == QLatin1String("title"))
                item.title = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (inItem && name == QLatin1String("link"))
                item.link = safeLink(xml.readElementText(QXmlStreamReader::IncludeChildElements));
            else if (inItem && name == QLatin1String("description"))
                item.description = xml.readElementText(QXmlStreamReader::IncludeChildElements).left(4096);
            else if (inItem && name == QLatin1String("pubDate"))
                item.published =
                    parseDate(xml.readElementText(QXmlStreamReader::IncludeChildElements));
            else if (inItem && name == QLatin1String("source"))
                item.source =
                    xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
        }
        else if (xml.isEndElement() && xml.name() == QLatin1String("item") && inItem)
        {
            inItem = false;
            item.title = cleanTitle(item.title, item.source);
            if (!item.title.isEmpty())
                result.items.append(item);
        }
    }
    if (xml.hasError() && result.items.isEmpty())
        result.error = QStringLiteral("Invalid RSS data: %1").arg(xml.errorString());
    else if (!sawChannel)
        result.error = QStringLiteral("Not an RSS feed");
    else if (result.items.isEmpty())
        result.error = QStringLiteral("RSS contains no items");
    if (!result.error.isEmpty())
        result.items.clear();
    return result;
}

QString normalizeLocale(const QString &name)
{
    QString s = name.trimmed();
    if (s.isEmpty() || s == "C" || s == "POSIX")
        return QStringLiteral("en_US");
    for (const QChar cut : {QChar('.'), QChar('@')})
    {
        const int i = s.indexOf(cut);
        if (i >= 0)
            s.truncate(i);
    }
    s.replace('-', '_');
    return s;
}

bool hasFeed(const QString &locale)
{
    const QString norm = normalizeLocale(locale);
    for (const auto &f : kFeeds)
        if (norm.compare(QLatin1String(f.locale), Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

QString feedUrlForLocale(const QString &locale)
{
    const QString norm = normalizeLocale(locale);
    for (const auto &f : kFeeds)
        if (norm.compare(QLatin1String(f.locale), Qt::CaseInsensitive) == 0)
            return QLatin1String(f.url);
    const QString language = norm.section('_', 0, 0) + '_';
    for (const auto &f : kFeeds)
        if (QLatin1String(f.locale).startsWith(language, Qt::CaseInsensitive))
            return QLatin1String(f.url);
    return QLatin1String(kFallbackFeed);
}

QStringList feedLocales()
{
    QStringList out;
    for (const auto &f : kFeeds)
        out << QLatin1String(f.locale);
    return out;
}
} // namespace luvarek::news
