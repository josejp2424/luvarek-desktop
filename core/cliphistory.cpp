// SPDX-License-Identifier: GPL-3.0-or-later
#include "cliphistory.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

namespace luvarek
{
namespace
{
QString fold(const QString &s)
{
    QString d = s.normalized(QString::NormalizationForm_D).toLower(), out;
    for (const QChar c : d)
        if (c.category() != QChar::Mark_NonSpacing)
            out += c;
    return out;
}
} // namespace

QString ClipHistory::Entry::title() const
{
    if (isImage())
        return QStringLiteral("%1 × %2").arg(image.width()).arg(image.height());
    return text.simplified().left(200);
}

void ClipHistory::setLimit(int limit)
{
    limit_ = std::clamp(limit, 5, 200);
    trim();
}

bool ClipHistory::addText(const QString &text, qint64 now)
{
    if (text.trimmed().isEmpty() || text.size() > MaxText)
        return false;
    // The newest copy again changes nothing; an older one moves up (keeping its pin).
    const Entry *newest = nullptr;
    for (const auto &e : list)
        if (!newest || e.time > newest->time)
            newest = &e;
    if (newest && !newest->isImage() && newest->text == text)
        return false;
    bool pinned = false;
    for (int i = 0; i < list.size(); ++i)
        if (!list[i].isImage() && list[i].text == text)
        {
            pinned = list[i].pinned;
            list.removeAt(i);
            break;
        }
    list.prepend(Entry{text, {}, pinned, now});
    sort();
    trim();
    return true;
}

bool ClipHistory::addImage(const QImage &image, qint64 now)
{
    if (image.isNull() || qint64(image.width()) * image.height() > 40'000'000)
        return false;
    for (int i = 0; i < list.size(); ++i)
        if (list[i].isImage() && list[i].image == image)
        {
            list.removeAt(i);
            break;
        }
    list.prepend(Entry{{}, image, false, now});
    sort();
    trim();
    return true;
}

void ClipHistory::pin(int index, bool on)
{
    if (index < 0 || index >= list.size())
        return;
    list[index].pinned = on;
    sort();
}

void ClipHistory::remove(int index)
{
    if (index >= 0 && index < list.size())
        list.removeAt(index);
}

void ClipHistory::clear()
{
    list.erase(std::remove_if(list.begin(), list.end(), [](const Entry &e) { return !e.pinned; }),
               list.end());
}

void ClipHistory::clearAll()
{
    list.clear();
}

void ClipHistory::sort()
{
    // Pinned first; within each group newest first (stable: same time keeps order).
    std::stable_sort(list.begin(), list.end(),
                     [](const Entry &a, const Entry &b)
                     {
                         if (a.pinned != b.pinned)
                             return a.pinned;
                         return a.time > b.time;
                     });
}

void ClipHistory::trim()
{
    int unpinned = 0, images = 0;
    for (int i = 0; i < list.size();)
    {
        const auto &e = list[i];
        if (e.pinned)
        {
            ++i;
            continue;
        }
        if ((e.isImage() && ++images > MaxImages) || ++unpinned > limit_)
        {
            if (!e.isImage())
                --unpinned;
            list.removeAt(i);
            continue;
        }
        ++i;
    }
}

QList<int> ClipHistory::search(const QString &query) const
{
    const auto words = fold(query).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    QList<int> out;
    for (int i = 0; i < list.size(); ++i)
    {
        const QString hay = fold(
            list[i].isImage() ? QStringLiteral("imagen image ") + list[i].title() : list[i].text);
        if (std::all_of(words.begin(), words.end(),
                        [&](const QString &w) { return hay.contains(w); }))
            out << i;
    }
    return out;
}

bool ClipHistory::save(const QString &path, bool remember) const
{
    QJsonArray a;
    for (const auto &e : list)
        if (!e.isImage() && (e.pinned || remember))
            a.append(QJsonObject{{"text", e.text}, {"pinned", e.pinned}, {"time", double(e.time)}});
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // copies can be private
    f.write(
        QJsonDocument(QJsonObject{{"version", 1}, {"entries", a}}).toJson(QJsonDocument::Compact));
    return f.commit();
}

bool ClipHistory::load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024 * 1024)
        return false;
    list.clear();
    for (const auto &v : QJsonDocument::fromJson(f.readAll()).object().value("entries").toArray())
    {
        const auto o = v.toObject();
        const QString text = o.value("text").toString();
        if (!text.trimmed().isEmpty() && text.size() <= MaxText)
            list << Entry{text, {}, o.value("pinned").toBool(), qint64(o.value("time").toDouble())};
    }
    sort();
    trim();
    return true;
}
} // namespace luvarek
