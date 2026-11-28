// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: clipboard history (the panel's clipboard applet). Pinned entries stay at the top
// and survive clearing; text can be kept across sessions, images only while running.
#pragma once
#include <QImage>
#include <QList>
#include <QString>

namespace luvarek
{
class ClipHistory
{
  public:
    struct Entry
    {
        QString text;
        QImage image; // when not null, an image entry
        bool pinned = false;
        qint64 time = 0; // seconds since epoch
        bool isImage() const
        {
            return !image.isNull();
        }
        QString title() const; // one line for lists
    };
    explicit ClipHistory(int limit = 30) : limit_(limit) {}
    void setLimit(int limit);
    int limit() const
    {
        return limit_;
    }
    // Newest first, pinned ones before the rest. Returns false when nothing was added
    // (empty or only white space, too big, or the same as the newest entry).
    bool addText(const QString &text, qint64 now);
    bool addImage(const QImage &image, qint64 now);
    void pin(int index, bool on);
    void remove(int index);
    void clear(); // keeps the pinned ones
    void clearAll(); // dev36: everything, pinned ones too
    const QList<Entry> &entries() const
    {
        return list;
    }
    // Indices of entries that contain every word of the query (case and accents ignored).
    QList<int> search(const QString &query) const;
    // Text entries (pinned always; the others only when `remember`) as JSON.
    bool save(const QString &path, bool remember) const;
    bool load(const QString &path);
    static constexpr int MaxText = 1 << 20; // bigger copies are not kept
    static constexpr int MaxImages = 5;

  private:
    void sort();
    void trim();
    int limit_;
    QList<Entry> list;
};
} // namespace luvarek
