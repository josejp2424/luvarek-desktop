// SPDX-License-Identifier: GPL-3.0-or-later
#include "i18n.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QTranslator>

#ifndef LUVAREK_TRANSLATIONS_DIR
#define LUVAREK_TRANSLATIONS_DIR "/usr/share/luvarek/translations"
#endif

namespace luvarek
{
QString ltr(const char *english, const char *disambiguation)
{
    return QCoreApplication::translate("Luvarek", english, disambiguation);
}

QString installTranslations()
{
    static QTranslator *translator = nullptr;
    if (translator || !QCoreApplication::instance())
        return translator ? translator->filePath() : QString();
    QStringList dirs;
    const QString env = qEnvironmentVariable("LUVAREK_TRANSLATIONS");
    if (!env.isEmpty())
        dirs << env;
    dirs << QCoreApplication::applicationDirPath() + "/translations"               // build tree
         << QCoreApplication::applicationDirPath() + "/../share/luvarek/translations" // installed
         << QStringLiteral(LUVAREK_TRANSLATIONS_DIR);
    // LANGUAGE (a list, e.g. "es_AR:es") wins over LANG, as for gettext programs.
    QStringList names;
    for (const QString &l : qEnvironmentVariable("LANGUAGE").split(':', Qt::SkipEmptyParts))
        names << l.section('.', 0, 0);
    names << QLocale::system().name();
    auto *t = new QTranslator(QCoreApplication::instance());
    for (const QString &name : names)
        for (const QString &code : {name, name.section('_', 0, 0)})
        {
            if (code.isEmpty() || code == "C" || code.startsWith("en"))
                return {}; // English: the text in the code
            for (const QString &dir : dirs)
                if (t->load("luvarek_" + code, dir) && QCoreApplication::installTranslator(t))
                {
                    translator = t;
                    return t->filePath();
                }
        }
    delete t;
    return {};
}
} // namespace luvarek
