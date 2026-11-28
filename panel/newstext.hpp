// SPDX-License-Identifier: GPL-3.0-or-later
// From Google News · Essora 3.0.0 by josejp2424 (Essora Project): its 11 interface languages,
// plus German (dev36).
// Month and weekday names are not here: they come from QLocale, for every language.
#pragma once
#include <QString>

namespace luvarek::newstext
{

enum Str
{
    S_NEWS_CALENDAR,
    S_LIVE_HEADLINES,
    S_POSITION,
    S_LEFT,
    S_RIGHT,
    S_LANGUAGE,
    S_AUTO,
    S_PREVIOUS,
    S_NEXT,
    S_OPEN,
    S_REFRESH,
    S_CLOSE,
    S_LOADING,
    S_FAILED,
    S_NO_NEWS,
    S_TODAY,
    S_SETTINGS,
    S_SOURCE,
    S_HEADLINE_OF, // %1 current, %2 total
    S_ABOUT,
    S_VERSION, // %1 version
    S_REGION,
    S_OFFLINE,
    S_COUNT
};

struct LangPack
{
    const char *code;       // config value
    const char *name;       // native name
    const char *feedLocale; // default news region for this language
    const char *ui[S_COUNT];
};

int languageCount();
const LangPack &language(int index);
// -1 for "auto", empty or unknown codes.
int languageIndex(const QString &code);
// First system language that has a pack, else English.
int systemLanguageIndex();
QString text(int languageIndex, Str key);
} // namespace luvarek::newstext
