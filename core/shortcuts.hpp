// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: keyboard shortcuts in one place. Config edits ~/.config/luvarek/shortcuts.json,
// the window manager reads it (and re-grabs the keys) within a second.
#pragma once
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>

namespace luvarek::shortcuts
{
// X modifier masks, as the window manager grabs them.
enum : uint16_t
{
    Shift = 1,
    Control = 4,
    Alt = 8,
    Super = 64
};
// dev30: "Super" alone is a tap — pressed and released with no other key in between.
constexpr uint32_t TapSuper = 0xffeb; // XK_Super_L; Super_R counts as the same tap
struct Key
{
    uint32_t sym = 0; // X keysym
    uint16_t mods = 0;
    bool operator==(const Key &o) const
    {
        return sym == o.sym && mods == o.mods;
    }
};
// "Super+Shift+Left", "Alt+F2", "Print": modifiers first, then an X key name.
std::optional<Key> parse(const QString &text);
QString format(const Key &key);
// What Config gets from a key press (Qt key and modifiers) as text; empty for a lone modifier.
QString fromQt(int qtKey, int qtModifiers, const QString &text = {});
// "Super" when the released key is Super/Meta and nothing else was pressed meanwhile.
QString fromQtTap(int qtKey);
// Canonical text ("alt+f2" -> "Alt+F2"), or empty when it is no shortcut.
QString normalized(const QString &text);

struct Action
{
    QString id;
    QString en; // English; label() translates it (dev36: translations/*.ts)
    QStringList defaults;
    bool editable = true; // the window switcher needs Alt+Tab (it ends when Alt is released)
};
const QList<Action> &actions();
QString label(const Action &);

struct Custom
{
    QString name, command;
    QStringList keys;
};
struct Config
{
    QMap<QString, QStringList> keys; // only what differs from the defaults
    QList<Custom> custom;
};
QString path();
Config load();
bool save(const Config &, QString *error = nullptr);
// The shortcuts an action has: the user's, else its defaults.
QStringList keysFor(const Config &, const QString &id);
// Who uses a shortcut: an action id, "custom:N", or empty.
QString owner(const Config &, const QString &key, const QString &except = {});
// Every shortcut that two entries share, as "key\towner1\towner2".
QStringList conflicts(const Config &);
} // namespace luvarek::shortcuts
