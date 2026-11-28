// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: what the launcher (Alt+Space) finds. Pure functions, tested without a display.
#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace luvarek::launcher
{
// Arithmetic: + - * / % ^, parentheses, sqrt sin cos tan log ln abs, pi e. A comma also
// works as decimal point ("2,5*4"). Nothing when the text is not an expression.
std::optional<double> calculate(const QString &text);
// "10 km to mi", "100 f en c", "2 GiB a MB": number, unit, to/a/en/in, unit.
std::optional<QString> convert(const QString &text);
// How a number is shown: up to 10 significant digits, no trailing zeros.
QString number(double value);
// How well text matches: 0 none, higher better. Words of the query may match any of
// the fields; the first field (the name) counts most.
int score(const QString &query, const QStringList &fields);
// Searchable text: lower case, accents removed.
QString fold(const QString &text);

struct Recent
{
    QString path, name;
    qint64 modified = 0; // seconds since epoch
};
// ~/.local/share/recently-used.xbel (written by GTK and Qt programs), newest first,
// only files that still exist.
QList<Recent> recentFiles(const QString &xbelPath, int limit = 50);

struct ConfigPage
{
    QString id, name, keywords; // keywords in English and Spanish, folded
};
const QList<ConfigPage> &configPages();
} // namespace luvarek::launcher
