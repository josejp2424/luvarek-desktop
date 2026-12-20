// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.4-44: Luvarek window decorations (see decorations.hpp for the format).
#include "decorations.hpp"
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMutexLocker>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <algorithm>
#include <cmath>

namespace luvarek
{
namespace
{
constexpr qint64 MaxImageBytes = 1024 * 1024;
constexpr int MaxCacheEntries = 512;

QString translated(const QJsonObject &tr, const QString &locale, const char *key)
{
    const QString l = locale.isEmpty() ? QLocale::system().name() : locale;
    for (const QString &k : {l, l.section('_', 0, 0)})
    {
        const QString v = tr.value(k).toObject().value(QLatin1String(key)).toString();
        if (!v.isEmpty())
            return v;
    }
    return {};
}
QString hex(unsigned rgb)
{
    return QColor::fromRgb(rgb & 0xffffffu).name();
}
// viewBox (or width/height) of an SVG, without rendering it.
QSizeF svgSize(const QByteArray &svg)
{
    QSvgRenderer r(svg);
    if (!r.isValid())
        return {};
    const QRectF box = r.viewBoxF();
    if (box.width() > 0 && box.height() > 0)
        return box.size();
    return r.defaultSize();
}
bool plainName(const QString &file)
{
    static const QRegularExpression ok(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}\\.(svg|png)$"));
    return ok.match(file).hasMatch() && !file.contains("..");
}
// Loads one image of the decoration; frames == 0 means "not a button strip".
bool loadAsset(const QString &dir, const QString &file, bool strip, DecorationAsset *out, QString *why)
{
    if (!plainName(file))
    {
        *why = QStringLiteral("\"%1\" is not a plain .svg or .png file name").arg(file);
        return false;
    }
    QFile f(dir + "/" + file);
    if (!f.open(QIODevice::ReadOnly))
    {
        *why = QStringLiteral("%1 is missing").arg(file);
        return false;
    }
    if (f.size() > MaxImageBytes)
    {
        *why = QStringLiteral("%1 is larger than 1 MiB").arg(file);
        return false;
    }
    const QByteArray data = f.readAll();
    DecorationAsset a;
    a.file = file;
    if (file.endsWith(".svg"))
    {
        const QSizeF s = svgSize(data);
        if (s.isEmpty())
        {
            *why = QStringLiteral("%1 is not a valid SVG image").arg(file);
            return false;
        }
        a.svg = data;
        a.width = s.width();
        a.height = s.height();
    }
    else
    {
        a.png = QImage::fromData(data, "PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (a.png.isNull())
        {
            *why = QStringLiteral("%1 is not a valid PNG image").arg(file);
            return false;
        }
        a.width = a.png.width();
        a.height = a.png.height();
    }
    if (strip)
    {
        const double ratio = a.width / a.height;
        const int frames = int(std::lround(ratio));
        if ((frames != 3 && frames != 6) || std::abs(ratio - frames) > 0.02)
        {
            *why = QStringLiteral("%1 must be a strip of 3 or 6 square frames (it is %2×%3)")
                       .arg(file)
                       .arg(a.width)
                       .arg(a.height);
            return false;
        }
        a.frames = frames;
    }
    *out = a;
    return true;
}
} // namespace

bool validDecorationId(const QString &id)
{
    static const QRegularExpression ok(QStringLiteral("^[a-z0-9][a-z0-9-]{0,47}$"));
    return ok.match(id).hasMatch();
}

bool parseDecorationLayout(const QString &layout, bool *left, std::array<int, 3> *rank)
{
    const QStringList parts = layout.split(':');
    if (parts.size() != 3 || parts[1] != "T")
        return false;
    const bool onLeft = !parts[0].isEmpty();
    const QString buttons = onLeft ? parts[0] : parts[2];
    if (onLeft == !parts[2].isEmpty() || buttons.size() != 3)
        return false;
    // The order from the outermost slot inward: left side reads left to right, right side
    // right to left.
    std::array<int, 3> r{-1, -1, -1};
    for (int k = 0; k < 3; ++k)
    {
        const QChar c = buttons.at(onLeft ? k : 2 - k);
        const int b = c == 'C' ? 0 : c == 'X' ? 1 : c == 'N' ? 2 : -1;
        if (b < 0 || r[b] >= 0)
            return false;
        r[b] = k;
    }
    if (left)
        *left = onLeft;
    if (rank)
        *rank = r;
    return true;
}

QByteArray applyDecorationColors(const QByteArray &svg, const DecorationColors &c)
{
    static const QRegularExpression style(
        QStringLiteral("(<style[^>]*\\bid\\s*=\\s*[\"']current-color-scheme[\"'][^>]*>)(.*?)(</style>)"),
        QRegularExpression::DotMatchesEverythingOption);
    QString text = QString::fromUtf8(svg);
    const auto m = style.match(text);
    if (!m.hasMatch())
        return svg;
    const QString css = QStringLiteral(".ColorScheme-Text{color:%1}.ColorScheme-Background{color:%2}"
                                       ".ColorScheme-Highlight{color:%3}.ColorScheme-HighlightedText{color:%4}"
                                       ".ColorScheme-NegativeText{color:%5}")
                            .arg(hex(c.text), hex(c.background), hex(c.highlight), hex(c.highlightedText),
                                 hex(c.negative));
    text.replace(m.capturedStart(2), m.capturedLength(2), css);
    return text.toUtf8();
}

QString DecorationTheme::displayName(const QString &locale) const
{
    const QString v = translated(translations, locale, "name");
    return v.isEmpty() ? name : v;
}
QString DecorationTheme::displayDescription(const QString &locale) const
{
    const QString v = translated(translations, locale, "description");
    return v.isEmpty() ? description : v;
}
bool DecorationTheme::gpl3() const
{
    return license == "GPL-3.0-only" || license == "GPL-3.0-or-later";
}

QImage DecorationTheme::image(const DecorationAsset &a, QSize size, const DecorationColors &c) const
{
    if (!a.valid() || size.width() <= 0 || size.height() <= 0 || size.width() > 8192 || size.height() > 512)
        return {};
    const QString key = QStringLiteral("%1|%2x%3|%4.%5.%6.%7.%8")
                            .arg(a.file)
                            .arg(size.width())
                            .arg(size.height())
                            .arg(c.text, 0, 16)
                            .arg(c.background, 0, 16)
                            .arg(c.highlight, 0, 16)
                            .arg(c.highlightedText, 0, 16)
                            .arg(c.negative, 0, 16);
    QMutexLocker guard(&lock);
    if (auto it = cache.constFind(key); it != cache.constEnd())
        return *it;
    QImage out;
    if (a.isSvg())
    {
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QSvgRenderer r(applyDecorationColors(a.svg, c));
        if (!r.isValid())
            return {};
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        r.setAspectRatioMode(Qt::IgnoreAspectRatio);
        r.render(&p, QRectF(QPointF(0, 0), QSizeF(size)));
    }
    else
        out = a.png.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (cache.size() >= MaxCacheEntries)
        cache.clear();
    cache.insert(key, out);
    return out;
}

QString userDecorationDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/luvarek/decorations";
}
QStringList decorationRoots()
{
    QStringList roots;
    const QString extra = qEnvironmentVariable("LUVAREK_DECORATIONS_DIR");
    if (!extra.isEmpty())
        roots << extra;
    for (const auto &r : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        roots << r + "/luvarek/decorations";
    roots.removeDuplicates();
    return roots;
}

std::shared_ptr<const DecorationTheme> loadDecoration(const QString &dir, QString *error)
{
    auto fail = [&](const QString &why) -> std::shared_ptr<const DecorationTheme>
    {
        if (error)
            *error = QStringLiteral("%1: %2").arg(dir, why);
        return nullptr;
    };
    QFile f(dir + "/decoration.json");
    if (!f.open(QIODevice::ReadOnly))
        return fail("no decoration.json");
    if (f.size() > 256 * 1024)
        return fail("decoration.json is larger than 256 KiB");
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject())
        return fail("decoration.json: " + pe.errorString());
    const QJsonObject o = doc.object();
    auto t = std::make_shared<DecorationTheme>();
    t->dir = QFileInfo(dir).absoluteFilePath();
    if (o.value("format").toInt() != 1)
        return fail("decoration.json: format must be 1");
    t->id = o.value("id").toString();
    if (!validDecorationId(t->id))
        return fail("decoration.json: id must be lowercase letters, digits and dashes");
    if (QFileInfo(dir).fileName() != t->id)
        return fail("decoration.json: id must be the folder name");
    t->name = o.value("name").toString().trimmed().left(80);
    if (t->name.isEmpty())
        return fail("decoration.json: name is missing");
    t->version = o.value("version").toString("1.0.0").left(20);
    t->author = o.value("author").toString().left(120);
    t->license = o.value("license").toString().left(40);
    t->description = o.value("description").toString().left(600);
    static const QRegularExpression code(QStringLiteral("^[a-z]{2,3}(_[A-Z]{2})?$"));
    const auto tr = o.value("translations").toObject();
    for (auto it = tr.begin(); it != tr.end(); ++it)
        if (code.match(it.key()).hasMatch() && it.value().isObject())
        {
            QJsonObject clean;
            const auto v = it.value().toObject();
            if (!v.value("name").toString().trimmed().isEmpty())
                clean.insert("name", v.value("name").toString().left(80));
            if (v.value("description").isString())
                clean.insert("description", v.value("description").toString().left(600));
            if (!clean.isEmpty())
                t->translations.insert(it.key(), clean);
        }
    t->layout = o.value("layout").toString(":T:NXC");
    if (!parseDecorationLayout(t->layout, &t->layoutLeft, &t->rank))
        return fail(QStringLiteral("decoration.json: layout \"%1\" is not supported (C, X and N together "
                                   "on one side, T in the middle, e.g. \":T:NXC\" or \"CNX:T:\")")
                        .arg(t->layout));
    const auto title = o.value("title").toObject();
    const QString align = title.value("align").toString("center");
    if (align != "center" && align != "left")
        return fail("decoration.json: title.align must be \"center\" or \"left\"");
    t->alignCenter = align == "center";
    const QString weight = title.value("weight").toString("medium");
    if (weight == "normal")
        t->weight = 400;
    else if (weight == "medium")
        t->weight = 500;
    else if (weight == "bold")
        t->weight = 700;
    else
        return fail("decoration.json: title.weight must be \"normal\", \"medium\" or \"bold\"");
    t->outline = title.value("outline").toBool(true);
    t->separator = title.value("separator").toBool(true);
    t->mirror = title.value("mirror").toBool(true);
    QString why;
    if (title.contains("background"))
    {
        if (!loadAsset(dir, title.value("background").toString(), false, &t->title, &why))
            return fail("title.background: " + why);
        const auto slice = title.value("slice").toArray();
        if (slice.size() != 2 || !slice[0].isDouble() || !slice[1].isDouble())
            return fail("decoration.json: title.slice must be [left, right]");
        t->sliceLeft = slice[0].toDouble();
        t->sliceRight = slice[1].toDouble();
        if (t->sliceLeft < 0 || t->sliceRight < 0 || t->sliceLeft + t->sliceRight >= t->title.width)
            return fail("decoration.json: title.slice must leave a middle part to stretch");
    }
    if (title.contains("inactive_background"))
    {
        if (!t->title.valid() || !loadAsset(dir, title.value("inactive_background").toString(), false, &t->inactiveTitle, &why))
            return fail("title.inactive_background: " + why);
        if (t->inactiveTitle.width != t->title.width || t->inactiveTitle.height != t->title.height)
            return fail("title.inactive_background: dimensions must match background");
    }
    for (const auto &key : {"active_text", "inactive_text"})
    {
        if (!title.contains(key)) continue;
        const QString value = title.value(key).toString();
        if (!QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$")).match(value).hasMatch())
            return fail("title: invalid caption color");
        if (QString::fromLatin1(key) == "active_text") t->activeText = value;
        else t->inactiveText = value;
    }
    const auto geometry = o.value("geometry").toObject();
    auto metric = [&](const char *key, int lo, int hi, int &out) {
        if (!geometry.contains(key)) return true;
        const auto v = geometry.value(key);
        if (!v.isDouble()) return false;
        const int n = v.toInt(-1);
        if (n < lo || n > hi || double(n) != v.toDouble()) return false;
        out = n; return true;
    };
    if (!metric("title_height",24,64,t->preferredHeight) || !metric("border",0,12,t->preferredBorder) ||
        !metric("corner_radius",0,30,t->preferredRadius)) return fail("decoration.json: invalid geometry");
    const auto buttons = o.value("buttons").toObject();
    t->buttonWidth = buttons.value("width").toInt(32);
    t->buttonMargin = buttons.value("margin").toInt(0);
    if (t->buttonWidth < 16 || t->buttonWidth > 48)
        return fail("decoration.json: buttons.width must be 16 to 48");
    if (t->buttonMargin < 0 || t->buttonMargin > 16)
        return fail("decoration.json: buttons.margin must be 0 to 16");
    static const char *names[] = {"close", "maximize", "minimize", "restore"};
    for (int i = 0; i < 4; ++i)
    {
        if (!buttons.contains(names[i]))
        {
            if (i == DecorationTheme::Restore)
                break; // optional: maximize is used for both states
            return fail(QStringLiteral("decoration.json: buttons.%1 is missing").arg(names[i]));
        }
        if (!loadAsset(dir, buttons.value(names[i]).toString(), true, &t->buttons[i], &why))
            return fail(QStringLiteral("buttons.%1: %2").arg(names[i], why));
    }
    t->system = !t->dir.startsWith(userDecorationDir());
    return t;
}

QList<std::shared_ptr<const DecorationTheme>> decorations()
{
    QList<std::shared_ptr<const DecorationTheme>> out;
    QSet<QString> seen;
    for (const auto &root : decorationRoots())
    {
        QDir d(root);
        for (const auto &name : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        {
            if (seen.contains(name) || !validDecorationId(name))
                continue;
            if (auto t = loadDecoration(d.filePath(name)))
            {
                seen.insert(name);
                out << t;
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b)
              { return a->displayName().localeAwareCompare(b->displayName()) < 0; });
    return out;
}

std::shared_ptr<const DecorationTheme> findDecoration(const QString &id, QString *error)
{
    if (!validDecorationId(id))
    {
        if (error)
            *error = QStringLiteral("\"%1\" is not a decoration id").arg(id);
        return nullptr;
    }
    QString last;
    for (const auto &root : decorationRoots())
        if (QFileInfo(root + "/" + id + "/decoration.json").isFile())
        {
            if (auto t = loadDecoration(root + "/" + id, &last))
                return t;
            break; // a broken user copy is reported, not silently replaced by the system one
        }
    if (error)
        *error = last.isEmpty() ? QStringLiteral("decoration \"%1\" is not installed").arg(id) : last;
    return nullptr;
}
} // namespace luvarek
