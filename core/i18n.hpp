// SPDX-License-Identifier: GPL-3.0-or-later
// dev36: Luvarek's translations. The code has the English text; each language is a Qt
// translation file, translations/luvarek_<lang>.ts, compiled to .qm at build time and
// installed in /usr/share/luvarek/translations.
//
//   luvarek::ltr("Clipboard history")               translated text
//   luvarek::ltr("Automatic", "refresh rate")        same English, another meaning
//   LTR_NOOP("Clock")                                marks a text kept in a table; translate it
//                                                    later with luvarek::ltr(pointer)
//
// tools/i18n.py update collects every ltr("…") and LTR_NOOP("…") of the source into the .ts
// files; ctest (i18n-check) fails when a language lacks a translation. Everything is in one
// context, "Luvarek": a text has one translation wherever it is used, unless it carries a
// disambiguation.
#pragma once
#include <QString>

#define LTR_NOOP(text) text

namespace luvarek
{
// The translation for the current language, or the English text.
QString ltr(const char *english, const char *disambiguation = nullptr);
// Loads the translation for QLocale::system() (es_AR, then es) into the application.
// setupApplication() calls it. Looks in $LUVAREK_TRANSLATIONS, next to the executable
// (translations/, for the build tree), in ../share/luvarek/translations from the executable
// and in the directory of CMAKE_INSTALL_PREFIX. Returns the file
// loaded, or an empty string (English).
QString installTranslations();
} // namespace luvarek
