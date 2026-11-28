// SPDX-License-Identifier: GPL-3.0-or-later
#include "shortcuts.hpp"
#include "i18n.hpp"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <Qt>

namespace luvarek::shortcuts
{
namespace
{
// X key names and their keysyms: what can be bound. Letters and digits are added below.
const QHash<QString, uint32_t> &named()
{
    static const QHash<QString, uint32_t> n = []
    {
        QHash<QString, uint32_t> m{{"space", 0x20},
                                   {"Tab", 0xff09},
                                   {"Return", 0xff0d},
                                   {"Escape", 0xff1b},
                                   {"BackSpace", 0xff08},
                                   {"Delete", 0xffff},
                                   {"Insert", 0xff63},
                                   {"Home", 0xff50},
                                   {"End", 0xff57},
                                   {"Page_Up", 0xff55},
                                   {"Page_Down", 0xff56},
                                   {"Left", 0xff51},
                                   {"Up", 0xff52},
                                   {"Right", 0xff53},
                                   {"Down", 0xff54},
                                   {"Print", 0xff61},
                                   {"Pause", 0xff13},
                                   {"Menu", 0xff67},
                                   {"minus", 0x2d},
                                   {"equal", 0x3d},
                                   {"comma", 0x2c},
                                   {"period", 0x2e},
                                   {"slash", 0x2f},
                                   {"semicolon", 0x3b},
                                   {"apostrophe", 0x27},
                                   {"bracketleft", 0x5b},
                                   {"bracketright", 0x5d},
                                   {"backslash", 0x5c},
                                   {"grave", 0x60},
                                   {"KP_Enter", 0xff8d},
                                   // Keys of multimedia keyboards.
                                   {"XF86Calculator", 0x1008ff1d},
                                   {"XF86Mail", 0x1008ff19},
                                   {"XF86WWW", 0x1008ff2e},
                                   {"XF86Explorer", 0x1008ff5d},
                                   {"XF86Search", 0x1008ff1b},
                                   {"XF86HomePage", 0x1008ff18},
                                   {"XF86Terminal", 0x1008ff80},
                                   {"XF86Tools", 0x1008ff81},
                                   {"XF86Favorites", 0x1008ff30},
                                   // dev30: Super pressed and released alone (a tap).
                                   {"Super", 0xffeb}};
        for (char c = 'a'; c <= 'z'; ++c)
            m.insert(QString(QChar(c)), uint32_t(c));
        for (char c = '0'; c <= '9'; ++c)
            m.insert(QString(QChar(c)), uint32_t(c));
        for (int f = 1; f <= 24; ++f)
            m.insert(QStringLiteral("F%1").arg(f), 0xffbe + f - 1);
        return m;
    }();
    return n;
}
QString nameOf(uint32_t sym)
{
    for (auto it = named().cbegin(); it != named().cend(); ++it)
        if (it.value() == sym)
            return it.key();
    return {};
}
QString configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek";
}
} // namespace

std::optional<Key> parse(const QString &text)
{
    const auto parts = text.trimmed().split('+', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return std::nullopt;
    Key k;
    for (int i = 0; i < parts.size() - 1; ++i)
    {
        const QString m = parts[i].trimmed().toLower();
        if (m == "super" || m == "meta" || m == "win" || m == "mod4")
            k.mods |= Super;
        else if (m == "ctrl" || m == "control")
            k.mods |= Control;
        else if (m == "alt" || m == "mod1")
            k.mods |= Alt;
        else if (m == "shift")
            k.mods |= Shift;
        else
            return std::nullopt;
    }
    QString key = parts.last().trimmed();
    auto it = named().find(key);
    if (it == named().end())
        for (auto n = named().cbegin(); n != named().cend(); ++n) // case-insensitive
            if (n.key().compare(key, Qt::CaseInsensitive) == 0)
            {
                it = named().find(n.key());
                break;
            }
    if (it == named().end())
        return std::nullopt;
    k.sym = it.value();
    if (k.sym == TapSuper && k.mods)
        return std::nullopt; // "Super" is a key of its own only alone
    return k;
}

QString format(const Key &k)
{
    QStringList p;
    if (k.mods & Super)
        p << "Super";
    if (k.mods & Control)
        p << "Ctrl";
    if (k.mods & Alt)
        p << "Alt";
    if (k.mods & Shift)
        p << "Shift";
    const QString name = nameOf(k.sym);
    if (name.isEmpty())
        return {};
    p << name.left(1).toUpper() + name.mid(1); // "v" → "V", "space" → "Space"; parse() ignores case
    return p.join('+');
}

QString normalized(const QString &text)
{
    const auto k = parse(text);
    return k ? format(*k) : QString();
}

QString fromQt(int key, int mods, const QString &text)
{
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt ||
        key == Qt::Key_Meta || key == Qt::Key_Super_L || key == Qt::Key_Super_R ||
        key == Qt::Key_AltGr || key == 0 || key == Qt::Key_unknown)
        return {};
    static const QHash<int, QString> keys{{Qt::Key_Space, "space"},
                                          {Qt::Key_Tab, "Tab"},
                                          {Qt::Key_Backtab, "Tab"},
                                          {Qt::Key_Return, "Return"},
                                          {Qt::Key_Enter, "KP_Enter"},
                                          {Qt::Key_Escape, "Escape"},
                                          {Qt::Key_Backspace, "BackSpace"},
                                          {Qt::Key_Delete, "Delete"},
                                          {Qt::Key_Insert, "Insert"},
                                          {Qt::Key_Home, "Home"},
                                          {Qt::Key_End, "End"},
                                          {Qt::Key_PageUp, "Page_Up"},
                                          {Qt::Key_PageDown, "Page_Down"},
                                          {Qt::Key_Left, "Left"},
                                          {Qt::Key_Up, "Up"},
                                          {Qt::Key_Right, "Right"},
                                          {Qt::Key_Down, "Down"},
                                          {Qt::Key_Print, "Print"},
                                          {Qt::Key_Pause, "Pause"},
                                          {Qt::Key_Menu, "Menu"},
                                          {Qt::Key_Minus, "minus"},
                                          {Qt::Key_Equal, "equal"},
                                          {Qt::Key_Comma, "comma"},
                                          {Qt::Key_Period, "period"},
                                          {Qt::Key_Slash, "slash"},
                                          {Qt::Key_Semicolon, "semicolon"},
                                          {Qt::Key_Apostrophe, "apostrophe"},
                                          {Qt::Key_BracketLeft, "bracketleft"},
                                          {Qt::Key_BracketRight, "bracketright"},
                                          {Qt::Key_Backslash, "backslash"},
                                          {Qt::Key_QuoteLeft, "grave"},
                                          {Qt::Key_Calculator, "XF86Calculator"},
                                          {Qt::Key_LaunchMail, "XF86Mail"},
                                          {Qt::Key_HomePage, "XF86HomePage"},
                                          {Qt::Key_Search, "XF86Search"},
                                          {Qt::Key_Explorer, "XF86Explorer"},
                                          {Qt::Key_Terminal, "XF86Terminal"},
                                          {Qt::Key_Tools, "XF86Tools"},
                                          {Qt::Key_Favorites, "XF86Favorites"},
                                          {Qt::Key_WWW, "XF86WWW"}};
    QString name;
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        name = QString(QChar('a' + key - Qt::Key_A));
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        name = QString(QChar('0' + key - Qt::Key_0));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        name = QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    else
        name = keys.value(key);
    Q_UNUSED(text);
    if (name.isEmpty())
        return {};
    Key k;
    k.sym = named().value(name);
    if (mods & Qt::MetaModifier)
        k.mods |= Super;
    if (mods & Qt::ControlModifier)
        k.mods |= Control;
    if (mods & Qt::AltModifier)
        k.mods |= Alt;
    if ((mods & Qt::ShiftModifier) && key != Qt::Key_Backtab)
        k.mods |= Shift;
    if (key == Qt::Key_Backtab)
        k.mods |= Shift;
    return format(k);
}

QString fromQtTap(int key)
{
    return key == Qt::Key_Meta || key == Qt::Key_Super_L || key == Qt::Key_Super_R
               ? QStringLiteral("Super")
               : QString();
}

const QList<Action> &actions()
{
    static const QList<Action> a{
        {"menu", LTR_NOOP("Open the menu"), {"Super+Space"}},
        // dev30: as Plasma's Overview (Super+W) and GNOME's Activities (Super alone).
        {"overview",
         LTR_NOOP("Overview of windows and desktops"),
         {"Super", "Super+W"}},
        {"run", LTR_NOOP("Launcher"), {"Alt+Space", "Alt+F2"}},
        {"window_menu", LTR_NOOP("Window menu"), {"Alt+F3"}},
        {"close", LTR_NOOP("Close window"), {"Alt+F4"}},
        {"tile_left", LTR_NOOP("Left half"), {"Super+Left"}},
        {"tile_right", LTR_NOOP("Right half"), {"Super+Right"}},
        {"maximize", LTR_NOOP("Maximize / top quarter"), {"Super+Up"}},
        {"restore_minimize",
         LTR_NOOP("Restore, minimize / bottom quarter"),
         {"Super+Down"}},
        {"show_desktop", LTR_NOOP("Show the desktop"), {"Super+d"}},
        {"monitor_left",
         LTR_NOOP("Window to the previous monitor"),
         {"Super+Shift+Left"}},
        {"monitor_right",
         LTR_NOOP("Window to the next monitor"),
         {"Super+Shift+Right"}},
        {"prev_desktop", LTR_NOOP("Previous workspace"), {"Ctrl+Alt+Left"}},
        {"next_desktop", LTR_NOOP("Next workspace"), {"Ctrl+Alt+Right"}},
        {"logout", LTR_NOOP("Logout dialog"), {"Ctrl+Alt+Escape"}},
        {"lock", LTR_NOOP("Lock the screen"), {"Super+l"}},
        {"screenshot_full", LTR_NOOP("Screenshot of the screen"), {"Print"}},
        {"screenshot_window", LTR_NOOP("Screenshot of the window"), {"Alt+Print"}},
        {"screenshot_area", LTR_NOOP("Screenshot of an area"), {"Shift+Print"}},
        {"clipboard", LTR_NOOP("Clipboard history"), {"Super+v"}},
        {"switch", LTR_NOOP("Switch windows"), {"Alt+Tab"}, false},
        {"switch_back",
         LTR_NOOP("Switch windows backwards"),
         {"Alt+Shift+Tab"},
         false}};
    return a;
}
QString label(const Action &a)
{
    return ltr(a.en.toUtf8().constData());
}

QString path()
{
    return configDir() + "/shortcuts.json";
}

Config load()
{
    Config c;
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly) || f.size() > 1024 * 1024)
        return c;
    const auto root = QJsonDocument::fromJson(f.readAll()).object();
    const auto keys = root.value("keys").toObject();
    for (auto it = keys.begin(); it != keys.end(); ++it)
    {
        QStringList list;
        for (const auto &v : it.value().toArray())
            if (const auto n = normalized(v.toString()); !n.isEmpty())
                list << n;
        c.keys.insert(it.key(), list);
    }
    for (const auto &v : root.value("custom").toArray())
    {
        const auto o = v.toObject();
        Custom cu{o.value("name").toString(), o.value("command").toString(), {}};
        for (const auto &k : o.value("keys").toArray())
            if (const auto n = normalized(k.toString()); !n.isEmpty())
                cu.keys << n;
        if (!cu.command.trimmed().isEmpty())
            c.custom << cu;
    }
    return c;
}

bool save(const Config &c, QString *error)
{
    QJsonObject keys;
    for (auto it = c.keys.cbegin(); it != c.keys.cend(); ++it)
        keys.insert(it.key(), QJsonArray::fromStringList(it.value()));
    QJsonArray custom;
    for (const auto &cu : c.custom)
        custom.append(QJsonObject{{"name", cu.name},
                                  {"command", cu.command},
                                  {"keys", QJsonArray::fromStringList(cu.keys)}});
    QDir().mkpath(configDir());
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly) ||
        f.write(QJsonDocument(QJsonObject{{"version", 1}, {"keys", keys}, {"custom", custom}})
                    .toJson()) < 0 ||
        !f.commit())
    {
        if (error)
            *error = "Cannot write " + path();
        return false;
    }
    return true;
}

QStringList keysFor(const Config &c, const QString &id)
{
    if (c.keys.contains(id))
        return c.keys.value(id);
    for (const auto &a : actions())
        if (a.id == id)
        {
            QStringList out;
            for (const auto &k : a.defaults)
                out << normalized(k);
            return out;
        }
    return {};
}

QString owner(const Config &c, const QString &key, const QString &except)
{
    const QString k = normalized(key);
    if (k.isEmpty())
        return {};
    for (const auto &a : actions())
        if (a.id != except && keysFor(c, a.id).contains(k))
            return a.id;
    for (int i = 0; i < c.custom.size(); ++i)
        if (QStringLiteral("custom:%1").arg(i) != except && c.custom[i].keys.contains(k))
            return QStringLiteral("custom:%1").arg(i);
    return {};
}

QStringList conflicts(const Config &c)
{
    QMap<QString, QStringList> users;
    for (const auto &a : actions())
        for (const auto &k : keysFor(c, a.id))
            users[k] << a.id;
    for (int i = 0; i < c.custom.size(); ++i)
        for (const auto &k : c.custom[i].keys)
            users[k] << QStringLiteral("custom:%1").arg(i);
    QStringList out;
    for (auto it = users.cbegin(); it != users.cend(); ++it)
        if (it.value().size() > 1)
            out << it.key() + "\t" + it.value().join('\t');
    return out;
}
} // namespace luvarek::shortcuts
