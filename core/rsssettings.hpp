// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QUrl>
namespace luvarek {
struct RssFeed {
    QString name, url;
    bool operator==(const RssFeed &) const = default;
};
inline constexpr int MaxRssFeeds = 20;
inline QList<RssFeed> defaultRssFeeds() {
    return {{"Essora News", "https://www.essora.org/blog/rss.xml"}};
}
inline QString validRssUrl(const QString &text) {
    const QUrl url(text.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != "https" && url.scheme() != "http") || text.size() > 2048)
        return {};
    return url.adjusted(QUrl::RemoveFragment).toString(QUrl::FullyEncoded);
}
inline QList<RssFeed> cleanRssFeeds(const QList<RssFeed> &feeds) {
    QList<RssFeed> out;
    QSet<QString> seen;
    for (const auto &feed : feeds) {
        const auto url = validRssUrl(feed.url);
        if (url.isEmpty() || seen.contains(url)) continue;
        const auto name = feed.name.simplified().left(64);
        out.append({name.isEmpty() ? QUrl(url).host() : name, url});
        seen.insert(url);
        if (out.size() >= MaxRssFeeds) break;
    }
    return out;
}
inline QByteArray encodeRssFeeds(const QList<RssFeed> &feeds) {
    QJsonArray array;
    for (const auto &feed : cleanRssFeeds(feeds))
        array.append(QJsonObject{{"name", feed.name}, {"url", feed.url}});
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}
inline QList<RssFeed> decodeRssFeeds(const QByteArray &bytes) {
    const auto doc = QJsonDocument::fromJson(bytes);
    if (!doc.isArray()) return defaultRssFeeds();
    QList<RssFeed> feeds;
    for (const auto &value : doc.array()) {
        const auto obj = value.toObject();
        feeds.append({obj.value("name").toString(), obj.value("url").toString()});
    }
    return cleanRssFeeds(feeds);
}
} // namespace luvarek
