// SPDX-License-Identifier: GPL-3.0-or-later
// From Google News · Essora 3.0.0 by josejp2424 (Essora Project).
// Google News RSS parsing and feed selection (no network here).
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace luvarek::news
{

struct NewsItem
{
    QString title;  // without the " - Source" suffix Google appends
    QString link;   // http(s) only; empty when the feed gave anything else
    QString source; // publisher name
    QDateTime published;
    QString description;
};

struct FeedResult
{
    QList<NewsItem> items;
    QString error; // empty on success
};

// Reads an RSS 2.0 document. External entities and DTDs are never loaded.
FeedResult parseFeed(const QByteArray &data, int maxItems = 80);

// "es-AR.UTF-8@euro" -> "es_AR"
QString normalizeLocale(const QString &name);
// Exact locale, then the first feed of the same language, then en_US.
QString feedUrlForLocale(const QString &locale);
// True when the table has a feed for exactly this locale.
bool hasFeed(const QString &locale);
// Every locale of the feed table, in table order.
QStringList feedLocales();
} // namespace luvarek::news
