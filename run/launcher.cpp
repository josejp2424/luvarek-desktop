// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher.hpp"
#include "../core/i18n.hpp"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>

namespace luvarek::launcher
{
namespace
{
// Recursive descent: expr = term (+|- term)*; term = power (*|/|% power)*;
// power = unary (^ power)?; unary = (+|-) unary | atom; atom = number | name | name(expr) | (expr)
class Parser
{
  public:
    explicit Parser(const QString &s) : t(s) {}
    std::optional<double> run()
    {
        auto v = expr();
        skip();
        if (!v || i != t.size() || !std::isfinite(*v))
            return std::nullopt;
        return v;
    }

  private:
    QString t;
    int i = 0;
    int depth = 0;
    void skip()
    {
        while (i < t.size() && t[i].isSpace())
            ++i;
    }
    bool eat(QChar c)
    {
        skip();
        if (i < t.size() && t[i] == c)
        {
            ++i;
            return true;
        }
        return false;
    }
    std::optional<double> expr()
    {
        if (++depth > 64)
            return std::nullopt;
        auto v = term();
        while (v)
        {
            if (eat('+'))
            {
                auto r = term();
                if (!r)
                    return std::nullopt;
                *v += *r;
            }
            else if (eat('-'))
            {
                auto r = term();
                if (!r)
                    return std::nullopt;
                *v -= *r;
            }
            else
                break;
        }
        --depth;
        return v;
    }
    std::optional<double> term()
    {
        auto v = power();
        while (v)
        {
            QChar op;
            skip();
            if (i < t.size() && (t[i] == '*' || t[i] == '/' || t[i] == '%' || t[i] == QChar(0xd7) ||
                                 t[i] == QChar(0xf7)))
                op = t[i++];
            else
                break;
            auto r = power();
            if (!r)
                return std::nullopt;
            if (op == '*' || op == QChar(0xd7))
                *v *= *r;
            else if (op == '%')
                *v = std::fmod(*v, *r);
            else
                *v /= *r;
        }
        return v;
    }
    std::optional<double> power()
    {
        auto v = unary();
        if (v && eat('^'))
        {
            auto r = power();
            if (!r)
                return std::nullopt;
            *v = std::pow(*v, *r);
        }
        return v;
    }
    std::optional<double> unary()
    {
        if (eat('-'))
        {
            auto v = unary();
            return v ? std::optional<double>(-*v) : std::nullopt;
        }
        if (eat('+'))
            return unary();
        return atom();
    }
    std::optional<double> atom()
    {
        skip();
        if (eat('('))
        {
            auto v = expr();
            if (!v || !eat(')'))
                return std::nullopt;
            return v;
        }
        const int start = i;
        if (i < t.size() && (t[i].isDigit() || t[i] == '.'))
        {
            while (i < t.size() && (t[i].isDigit() || t[i] == '.'))
                ++i;
            if (i < t.size() && (t[i] == 'e' || t[i] == 'E') && i + 1 < t.size() &&
                (t[i + 1].isDigit() ||
                 ((t[i + 1] == '-' || t[i + 1] == '+') && i + 2 < t.size() && t[i + 2].isDigit())))
            {
                i += 2;
                while (i < t.size() && t[i].isDigit())
                    ++i;
            }
            bool ok = false;
            const double v = t.mid(start, i - start).toDouble(&ok);
            if (!ok)
                return std::nullopt;
            return v;
        }
        while (i < t.size() && t[i].isLetter())
            ++i;
        const QString name = t.mid(start, i - start).toLower();
        if (name.isEmpty())
            return std::nullopt;
        if (name == "pi" || name == QString(QChar(0x3c0)))
            return M_PI;
        if (name == "e")
            return M_E;
        static const QHash<QString, double (*)(double)> functions{{"sqrt", [](double x) { return std::sqrt(x); }},
                                                                  {"raiz", [](double x) { return std::sqrt(x); }},
                                                                  {"sin", [](double x) { return std::sin(x); }},
                                                                  {"sen", [](double x) { return std::sin(x); }},
                                                                  {"cos", [](double x) { return std::cos(x); }},
                                                                  {"tan", [](double x) { return std::tan(x); }},
                                                                  {"log", [](double x) { return std::log10(x); }},
                                                                  {"ln", [](double x) { return std::log(x); }},
                                                                  {"abs", [](double x) { return std::fabs(x); }}};
        const auto f = functions.find(name);
        if (f == functions.end() || !eat('('))
            return std::nullopt;
        auto v = expr();
        if (!v || !eat(')'))
            return std::nullopt;
        return f.value()(*v);
    }
};

struct Unit
{
    QString kind;
    double factor; // to the base unit of its kind
};
const QHash<QString, Unit> &units()
{
    static const QHash<QString, Unit> u{// length: metre
                                        {"mm", {"length", 0.001}},
                                        {"cm", {"length", 0.01}},
                                        {"m", {"length", 1}},
                                        {"km", {"length", 1000}},
                                        {"in", {"length", 0.0254}},
                                        {"inch", {"length", 0.0254}},
                                        {"pulgadas", {"length", 0.0254}},
                                        {"ft", {"length", 0.3048}},
                                        {"pies", {"length", 0.3048}},
                                        {"yd", {"length", 0.9144}},
                                        {"mi", {"length", 1609.344}},
                                        {"millas", {"length", 1609.344}},
                                        // mass: kilogram
                                        {"mg", {"mass", 1e-6}},
                                        {"g", {"mass", 0.001}},
                                        {"kg", {"mass", 1}},
                                        {"t", {"mass", 1000}},
                                        {"lb", {"mass", 0.45359237}},
                                        {"libras", {"mass", 0.45359237}},
                                        {"oz", {"mass", 0.028349523125}},
                                        // volume: litre
                                        {"ml", {"volume", 0.001}},
                                        {"l", {"volume", 1}},
                                        {"gal", {"volume", 3.785411784}},
                                        // time: second
                                        {"s", {"time", 1}},
                                        {"seg", {"time", 1}},
                                        {"min", {"time", 60}},
                                        {"h", {"time", 3600}},
                                        {"d", {"time", 86400}},
                                        {"dias", {"time", 86400}},
                                        // data: byte (KB = 1000, KiB = 1024)
                                        {"b", {"data", 1}},
                                        {"kb", {"data", 1e3}},
                                        {"mb", {"data", 1e6}},
                                        {"gb", {"data", 1e9}},
                                        {"tb", {"data", 1e12}},
                                        {"kib", {"data", 1024.0}},
                                        {"mib", {"data", 1048576.0}},
                                        {"gib", {"data", 1073741824.0}},
                                        {"tib", {"data", 1099511627776.0}},
                                        // speed: metre per second
                                        {"km/h", {"speed", 1 / 3.6}},
                                        {"kmh", {"speed", 1 / 3.6}},
                                        {"mph", {"speed", 0.44704}},
                                        {"m/s", {"speed", 1}},
                                        // temperature: special
                                        {"c", {"temp", 0}},
                                        {"f", {"temp", 0}},
                                        {"k", {"temp", 0}}};
    return u;
}
double toKelvin(double v, const QString &u)
{
    return u == "c" ? v + 273.15 : u == "f" ? (v - 32) * 5 / 9 + 273.15 : v;
}
double fromKelvin(double v, const QString &u)
{
    return u == "c" ? v - 273.15 : u == "f" ? (v - 273.15) * 9 / 5 + 32 : v;
}
QString unitName(const QString &u)
{
    if (u == "c")
        return QStringLiteral("°C");
    if (u == "f")
        return QStringLiteral("°F");
    if (u == "k")
        return QStringLiteral("K");
    static const QHash<QString, QString> pretty{
        {"kib", "KiB"}, {"mib", "MiB"}, {"gib", "GiB"}, {"tib", "TiB"}, {"kb", "KB"}, {"mb", "MB"},
        {"gb", "GB"},   {"tb", "TB"},   {"b", "B"},     {"l", "L"},     {"ml", "mL"}};
    return pretty.value(u, u);
}
} // namespace

QString fold(const QString &text)
{
    QString d = text.normalized(QString::NormalizationForm_D).toLower();
    QString out;
    out.reserve(d.size());
    for (const QChar c : d)
        if (c.category() != QChar::Mark_NonSpacing)
            out += c;
    return out;
}

std::optional<double> calculate(const QString &text)
{
    QString s = text.trimmed();
    if (s.startsWith('='))
        s = s.mid(1);
    // An expression has an operator or a function, not only a number or a word.
    static const QRegularExpression looks(QStringLiteral(R"(^[\s\d.,()+\-*/%^×÷a-zA-Zπ]+$)"));
    static const QRegularExpression hasOperator(QStringLiteral(R"([+\-*/%^×÷(])"));
    if (s.isEmpty() || !looks.match(s).hasMatch() || !hasOperator.match(s).hasMatch())
        return std::nullopt;
    // "2,5" is a decimal comma when there is no other use for it (no function arguments).
    s.replace(',', '.');
    return Parser(s).run();
}

QString number(double value)
{
    if (std::fabs(value) < 1e-12)
        value = 0;
    QString s = QString::number(value, 'g', 10);
    if (s.contains('e'))
        return s;
    return s;
}

std::optional<QString> convert(const QString &text)
{
    static const QRegularExpression re(
        QStringLiteral(R"(^\s*(-?[\d.,]+)\s*([a-zA-Z/°]+)\s+(?:to|in|a|en)\s+([a-zA-Z/°]+)\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(fold(text));
    if (!m.hasMatch())
        return std::nullopt;
    bool ok = false;
    const double v = QString(m.captured(1)).replace(',', '.').toDouble(&ok);
    QString from = m.captured(2).toLower().remove(QChar(0xb0)),
            to = m.captured(3).toLower().remove(QChar(0xb0));
    if (!ok || !units().contains(from) || !units().contains(to))
        return std::nullopt;
    const auto a = units().value(from), b = units().value(to);
    if (a.kind != b.kind)
        return std::nullopt;
    const double r = a.kind == "temp" ? fromKelvin(toKelvin(v, from), to) : v * a.factor / b.factor;
    return number(v) + " " + unitName(from) + " = " + number(r) + " " + unitName(to);
}

int score(const QString &query, const QStringList &fields)
{
    const auto words =
        fold(query).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (words.isEmpty() || fields.isEmpty())
        return 0;
    const QString name = fold(fields.first());
    QStringList others;
    for (int i = 1; i < fields.size(); ++i)
        others << fold(fields[i]);
    int total = 0;
    for (const auto &w : words)
    {
        int best = 0;
        if (name == w)
            best = 100;
        else if (name.startsWith(w))
            best = 80;
        else if (name.contains(QRegularExpression("\\b" + QRegularExpression::escape(w))))
            best = 60;
        else if (name.contains(w))
            best = 40;
        else
            for (const auto &o : others)
            {
                if (o.contains(QRegularExpression("\\b" + QRegularExpression::escape(w))))
                    best = std::max(best, 25);
                else if (w.size() >= 3 && o.contains(w))
                    best = std::max(best, 10);
            }
        if (!best)
            return 0; // every word has to match something
        total += best;
    }
    return total;
}

QList<Recent> recentFiles(const QString &xbelPath, int limit)
{
    QList<Recent> out;
    QFile f(xbelPath);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 32 * 1024 * 1024)
        return out;
    QXmlStreamReader x(&f);
    while (!x.atEnd())
    {
        x.readNext();
        if (!x.isStartElement() || x.name() != QLatin1String("bookmark"))
            continue;
        const QUrl url(x.attributes().value("href").toString());
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        QString stamp = x.attributes().value("modified").toString();
        if (stamp.isEmpty())
            stamp = x.attributes().value("visited").toString();
        Recent r{path, QFileInfo(path).fileName(),
                 QDateTime::fromString(stamp, Qt::ISODate).toSecsSinceEpoch()};
        out << r;
    }
    std::sort(out.begin(), out.end(),
              [](const Recent &a, const Recent &b) { return a.modified > b.modified; });
    QList<Recent> existing;
    for (const auto &r : out)
    {
        if (existing.size() >= limit)
            break;
        if (QFileInfo(r.path).isFile() &&
            std::none_of(existing.begin(), existing.end(),
                         [&](const Recent &e) { return e.path == r.path; }))
            existing << r;
    }
    return existing;
}

const QList<ConfigPage> &configPages()
{
    static const QList<ConfigPage> pages = []
    {
        QList<ConfigPage> p{
            {"globalthemes", luvarek::ltr("Global themes"),
             "global themes temas globales look"},
            {"appearance", luvarek::ltr("Appearance"),
             "appearance apariencia colors colores qt gtk icons iconos fonts fuentes cursor"},
            {"windows", luvarek::ltr("Windows"),
             "windows ventanas title titulo border borde buttons botones"},
            {"panel", luvarek::ltr("Panel"),
             "panel taskbar barra de tareas tray bandeja clock reloj"},
            {"menu", luvarek::ltr("Menu"), "menu menu launcher"},
            {"workspaces", luvarek::ltr("Workspaces"),
             "workspaces escritorios virtual desktops"},
            {"desktop", luvarek::ltr("Desktop"), "desktop escritorio wallpaper fondo rox icons"},
            {"picom", "Picom",
             "picom compositor composicion shadows sombras transparency transparencia rounded "
             "esquinas"},
            {"widgets", luvarek::ltr("Widgets"), "widgets desklet weather clima cpu ram"},
            {"autostart", luvarek::ltr("Autostart"), "autostart inicio automatico startup"},
            {"notifications", luvarek::ltr("Notifications"),
             "notifications notificaciones do not disturb no molestar"},
            {"session", luvarek::ltr("Lock, power & keyboard"),
             "lock bloqueo power energia suspend suspender keyboard teclado layout distribucion"},
            {"displays", luvarek::ltr("Screens"),
             "screens pantallas displays monitors monitores resolution resolucion scale escala "
             "rotation rotacion"},
            {"shortcuts", luvarek::ltr("Shortcuts"), "shortcuts atajos keys teclas"},
            {"logout", luvarek::ltr("Logout"), "logout cerrar sesion shutdown apagar"},
            {"about", luvarek::ltr("About"), "about acerca version"}};
        for (auto &page : p)
            page.keywords = fold(page.keywords);
        return p;
    }();
    return pages;
}
} // namespace luvarek::launcher
