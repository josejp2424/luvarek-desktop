// SPDX-License-Identifier: GPL-3.0-or-later
// dev36: the compiled translations load and translate (argument: the directory of the .qm).
#include "i18n.hpp"
#include <QCoreApplication>
#include <QTranslator>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void check(bool ok, const char *what, const QString &got = {})
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s (%s)\n", what, qPrintable(got));
        ++failures;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    // Spanish (Argentina) through LANG: es_AR falls back to luvarek_es.
    qputenv("LANG", "es_AR.UTF-8");
    qunsetenv("LC_ALL");
    qunsetenv("LC_MESSAGES");
    qunsetenv("LANGUAGE");
    qputenv("LUVAREK_TRANSLATIONS", argv[1]);
    QCoreApplication app(argc, argv);
    const QString file = luvarek::installTranslations();
    check(file.endsWith("luvarek_es.qm"), "es_AR loads luvarek_es.qm", file);
    QString t = luvarek::ltr("Clipboard history (Super+V)");
    check(t == QString::fromUtf8("Historial del portapapeles (Super+V)"), "Spanish text", t);
    t = luvarek::ltr("Remove");
    check(t == "Quitar", "Remove", t);
    t = luvarek::ltr("Remove", "delete files");
    check(t == "Eliminar", "Remove (delete files)", t);
    t = luvarek::ltr("The same as %1").arg("HDMI-1");
    check(t == QString::fromUtf8("Lo mismo que HDMI-1"), "placeholder", t);
    t = luvarek::ltr("Not a text of Luvarek");
    check(t == "Not a text of Luvarek", "unknown text stays English", t);
    // Every language: one text of the old tables and one of the new ones.
    const char *langs[] = {"es", "pt", "fr", "de", "it", "ca", "hu", "ru", "ar", "ja", "zh"};
    for (const char *l : langs)
    {
        QTranslator tr;
        const bool loaded = tr.load(QString("luvarek_") + l, argv[1]);
        check(loaded, l, "not loaded");
        const QString a = tr.translate("Luvarek", "Log out");
        const QString b = tr.translate("Luvarek", "Clipboard");
        check(!a.isEmpty() && a != "Log out", l, a);
        check(!b.isEmpty() && b != "Clipboard", l, b);
    }
    std::printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
