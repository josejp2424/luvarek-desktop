// SPDX-License-Identifier: GPL-3.0-or-later
// From Google News · Essora 3.0.0 by josejp2424 (Essora Project): its 11 interface languages,
// plus German (dev36), the twelfth language of the rest of Luvarek.
#include "newstext.hpp"
#include <QLocale>
#include <QStringList>
#include <iterator>

namespace luvarek::newstext
{

namespace
{
// clang-format off
const LangPack kLangs[] = {
    {"en", "English", "en_US",
     {"News & Calendar", "Live headlines", "Position", "Left", "Right", "Language", "Automatic",
      "Previous", "Next", "Open", "Refresh", "Close", "Loading news…", "Could not load news.",
      "No news available.", "Today", "Settings", "Source", "Headline %1 of %2", "About",
      "Version %1", "News region", "Offline — showing saved headlines"}},
    {"es", "Español", "es_AR",
     {"Noticias y calendario", "Titulares en vivo", "Posición", "Izquierda", "Derecha", "Idioma",
      "Automático", "Anterior", "Siguiente", "Abrir", "Actualizar", "Cerrar",
      "Cargando noticias…", "No se pudieron cargar las noticias.", "No hay noticias disponibles.",
      "Hoy", "Configuración", "Fuente", "Titular %1 de %2", "Acerca de", "Versión %1",
      "Región de noticias", "Sin conexión: titulares guardados"}},
    {"fr", "Français", "fr_FR",
     {"Actualités et calendrier", "Titres en direct", "Position", "Gauche", "Droite", "Langue",
      "Automatique", "Précédent", "Suivant", "Ouvrir", "Actualiser", "Fermer",
      "Chargement des actualités…", "Impossible de charger les actualités.",
      "Aucune actualité disponible.", "Aujourd’hui", "Paramètres", "Source", "Titre %1 sur %2",
      "À propos", "Version %1", "Région des actualités", "Hors ligne — titres enregistrés"}},
    {"it", "Italiano", "it_IT",
     {"Notizie e calendario", "Titoli in diretta", "Posizione", "Sinistra", "Destra", "Lingua",
      "Automatico", "Precedente", "Successivo", "Apri", "Aggiorna", "Chiudi",
      "Caricamento notizie…", "Impossibile caricare le notizie.", "Nessuna notizia disponibile.",
      "Oggi", "Impostazioni", "Fonte", "Titolo %1 di %2", "Informazioni", "Versione %1",
      "Regione delle notizie", "Offline — titoli salvati"}},
    // dev36: German, which the rest of Luvarek has too.
    {"de", "Deutsch", "de_DE",
     {"Nachrichten und Kalender", "Aktuelle Schlagzeilen", "Position", "Links", "Rechts", "Sprache",
      "Automatisch", "Zurück", "Weiter", "Öffnen", "Aktualisieren", "Schließen",
      "Nachrichten werden geladen…", "Die Nachrichten konnten nicht geladen werden.",
      "Keine Nachrichten verfügbar.", "Heute", "Einstellungen", "Quelle", "Schlagzeile %1 von %2",
      "Über", "Version %1", "Nachrichtenregion", "Offline — gespeicherte Schlagzeilen"}},
    {"pt", "Português", "pt_BR",
     {"Notícias e calendário", "Manchetes ao vivo", "Posição", "Esquerda", "Direita", "Idioma",
      "Automático", "Anterior", "Próximo", "Abrir", "Atualizar", "Fechar",
      "Carregando notícias…", "Não foi possível carregar as notícias.",
      "Nenhuma notícia disponível.", "Hoje", "Configurações", "Fonte", "Manchete %1 de %2",
      "Sobre", "Versão %1", "Região das notícias", "Sem conexão — manchetes salvas"}},
    {"ca", "Català", "ca_ES",
     {"Notícies i calendari", "Titulars en directe", "Posició", "Esquerra", "Dreta", "Idioma",
      "Automàtic", "Anterior", "Següent", "Obre", "Actualitza", "Tanca", "Carregant notícies…",
      "No s'han pogut carregar les notícies.", "No hi ha notícies disponibles.", "Avui",
      "Configuració", "Font", "Titular %1 de %2", "Quant a", "Versió %1",
      "Regió de les notícies", "Sense connexió — titulars desats"}},
    {"hu", "Magyar", "hu_HU",
     {"Hírek és naptár", "Élő hírek", "Pozíció", "Bal", "Jobb", "Nyelv", "Automatikus", "Előző",
      "Következő", "Megnyitás", "Frissítés", "Bezárás", "Hírek betöltése…",
      "A hírek betöltése sikertelen.", "Nincs elérhető hír.", "Ma", "Beállítások", "Forrás",
      "%1 / %2 hír", "Névjegy", "Verzió: %1", "Hírek régiója", "Offline — mentett hírek"}},
    {"ru", "Русский", "ru_RU",
     {"Новости и календарь", "Свежие заголовки", "Позиция", "Слева", "Справа", "Язык",
      "Автоматически", "Назад", "Далее", "Открыть", "Обновить", "Закрыть", "Загрузка новостей…",
      "Не удалось загрузить новости.", "Нет доступных новостей.", "Сегодня", "Настройки",
      "Источник", "Заголовок %1 из %2", "О программе", "Версия %1", "Регион новостей",
      "Нет сети — сохранённые заголовки"}},
    {"ja", "日本語", "ja_JP",
     {"ニュースとカレンダー", "最新ヘッドライン", "位置", "左", "右", "言語", "自動", "前へ", "次へ",
      "開く", "更新", "閉じる", "ニュースを読み込み中…", "ニュースを読み込めませんでした。",
      "ニュースはありません。", "今日", "設定", "提供元", "%1 / %2 件", "このアプリについて",
      "バージョン %1", "ニュースの地域", "オフライン — 保存済みの見出し"}},
    {"zh", "中文", "zh_CN",
     {"新闻与日历", "实时头条", "位置", "左侧", "右侧", "语言", "自动", "上一条", "下一条", "打开",
      "刷新", "关闭", "正在加载新闻…", "无法加载新闻。", "暂无新闻。", "今天", "设置", "来源",
      "第 %1 条，共 %2 条", "关于", "版本 %1", "新闻地区", "离线 — 已保存的头条"}},
    {"ar", "العربية", "ar_SA",
     {"الأخبار والتقويم", "أحدث العناوين", "الموضع", "يسار", "يمين", "اللغة", "تلقائي", "السابق",
      "التالي", "فتح", "تحديث", "إغلاق", "جارٍ تحميل الأخبار…", "تعذر تحميل الأخبار.",
      "لا توجد أخبار متاحة.", "اليوم", "الإعدادات", "المصدر", "العنوان %1 من %2", "حول",
      "الإصدار %1", "منطقة الأخبار", "غير متصل — عناوين محفوظة"}},
};
// clang-format on
} // namespace

int languageCount()
{
    return int(std::size(kLangs));
}
const LangPack &language(int index)
{
    return kLangs[(index >= 0 && index < languageCount()) ? index : 0];
}
int languageIndex(const QString &code)
{
    if (code.isEmpty() || code == "auto")
        return -1;
    for (int i = 0; i < languageCount(); ++i)
        if (code == QLatin1String(kLangs[i].code))
            return i;
    return -1;
}
int systemLanguageIndex()
{
    for (const QString &name : QLocale::system().uiLanguages())
        for (int i = 0; i < languageCount(); ++i)
            if (name.startsWith(QLatin1String(kLangs[i].code)))
                return i;
    return 0;
}
QString text(int languageIndex, Str key)
{
    return QString::fromUtf8(language(languageIndex).ui[key]);
}
} // namespace luvarek::newstext
