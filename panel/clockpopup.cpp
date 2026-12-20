// SPDX-License-Identifier: GPL-3.0-or-later
// The panel clock's popup. Calendar and news ported from Google News · Essora 3.0.0
// by josejp2424 (Essora Project).
#include "clockpopup.hpp"
#include "core.hpp"
#include "i18n.hpp"
#include <QComboBox>
#include <QCryptographicHash>
#include <QSignalBlocker>
#include "newstext.hpp"
#include "notificationlist.hpp"
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QTextLayout>
#include <QTextDocumentFragment>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace luvarek
{
using namespace newstext;
namespace
{
constexpr qint64 kMaxFeedBytes = 4 * 1024 * 1024;
constexpr int kRefreshMinutes = 30;
constexpr int kGap = 4;

QString capitalized(QString s)
{
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}
double luminance(const QColor &c)
{
    auto channel = [](double v)
    { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double contrast(const QColor &a, const QColor &b)
{
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
QColor faded(const QColor &c, double alpha, const QColor &over)
{
    return QColor::fromRgbF(c.redF() * alpha + over.redF() * (1 - alpha),
                            c.greenF() * alpha + over.greenF() * (1 - alpha),
                            c.blueF() * alpha + over.blueF() * (1 - alpha));
}
QIcon themed(const char *symbolic, const char *plain)
{
    return QIcon::fromTheme(QLatin1String(symbolic), QIcon::fromTheme(QLatin1String(plain)));
}
QString elideLines(const QString &text, const QFont &font, int width, int lines)
{
    if (width <= 0)
        return text;
    QTextLayout layout(text, font);
    layout.beginLayout();
    QString out;
    for (int i = 0; i < lines; ++i)
    {
        QTextLine line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(width);
        if (i == lines - 1 && line.textStart() + line.textLength() < text.size())
        {
            out += QFontMetrics(font).elidedText(text.mid(line.textStart()), Qt::ElideRight, width);
            break;
        }
        out += text.mid(line.textStart(), line.textLength());
    }
    layout.endLayout();
    return out;
}
QToolButton *toolButton(QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setIconSize(QSize(16, 16));
    return b;
}
} // namespace

// ---------------------------------------------------------------- calendar

CalendarView::CalendarView(QWidget *parent) : QWidget(parent)
{
    const QDate today = QDate::currentDate();
    shownYear = today.year();
    shownMonth = today.month();
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}
void CalendarView::setMonth(int year, int month)
{
    shownYear = year;
    shownMonth = month;
    update();
}
void CalendarView::setCalendarLocale(const QLocale &locale)
{
    calendarLocale = locale;
    update();
}
QDate CalendarView::firstCell() const
{
    const QDate first(shownYear, shownMonth, 1);
    const int offset = (first.dayOfWeek() - int(calendarLocale.firstDayOfWeek()) + 7) % 7;
    return first.addDays(-offset);
}
QSize CalendarView::sizeHint() const
{
    const QFontMetrics fm(font());
    const int cell = std::max(26, fm.height() + 10);
    return {7 * 34, fm.height() + 6 + 6 * cell};
}
void CalendarView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const QColor bg = pal.color(QPalette::Window), fg = pal.color(QPalette::WindowText);
    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.82);
    small.setWeight(QFont::Bold);
    const QFontMetrics sfm(small);
    const int headerH = QFontMetrics(font()).height() + 6;
    const int cellH = (height() - headerH) / 6;
    const double cellW = width() / 7.0;
    const bool rtl = layoutDirection() == Qt::RightToLeft;
    auto column = [&](int i) { return rtl ? 6 - i : i; };
    p.setFont(small);
    p.setPen(faded(fg, 0.66, bg));
    for (int i = 0; i < 7; ++i)
    {
        const int day = (int(calendarLocale.firstDayOfWeek()) - 1 + i) % 7 + 1;
        QString name = calendarLocale.dayName(day, QLocale::ShortFormat);
        if (name.endsWith('.'))
            name.chop(1);
        p.drawText(QRectF(column(i) * cellW, 0, cellW, headerH), Qt::AlignCenter,
                   sfm.elidedText(capitalized(name), Qt::ElideRight, int(cellW)));
    }
    QFont dayFont = font();
    dayFont.setPointSizeF(font().pointSizeF() * 0.92);
    QFont todayFont = dayFont;
    todayFont.setWeight(QFont::ExtraBold);
    const QDate today = QDate::currentDate();
    QDate d = firstCell();
    for (int row = 0; row < 6; ++row)
        for (int i = 0; i < 7; ++i, d = d.addDays(1))
        {
            const QRectF r(column(i) * cellW + 1, headerH + row * cellH + 1, cellW - 2, cellH - 2);
            if (d == today)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(pal.color(QPalette::Highlight));
                p.drawRoundedRect(r, 4, 4);
                p.setPen(pal.color(QPalette::HighlightedText));
                p.setFont(todayFont);
            }
            else
            {
                p.setPen(d.month() == shownMonth ? fg : faded(fg, 0.32, bg));
                p.setFont(dayFont);
            }
            p.drawText(r, Qt::AlignCenter, QString::number(d.day()));
        }
}
void CalendarView::wheelEvent(QWheelEvent *e)
{
    const int dy = e->angleDelta().y();
    if (dy != 0)
        emit monthStep(dy > 0 ? -1 : 1);
    e->accept();
}

// ---------------------------------------------------------------- popup

ClockPopup::ClockPopup(QWidget *parent) : QFrame(parent, Qt::Popup)
{
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_DeleteOnClose, false);
    feedFile = qEnvironmentVariable("LUVAREK_NEWS_FEED_FILE");
    network = new QNetworkAccessManager(this);
    autoRefresh.setInterval(kRefreshMinutes * 60 * 1000);
    connect(&autoRefresh, &QTimer::timeout, this, [this] {
        if (!fetched.isValid() || fetched.secsTo(QDateTime::currentDateTime()) >= (customSource() ? 60 : kRefreshMinutes) * 60)
            refresh();
    });
    buildUi();
    syncSources();
    applyTexts();
}

int ClockPopup::lang() const
{
    return systemLanguageIndex();
}
QString ClockPopup::t(int key) const
{
    return text(lang(), Str(key));
}
QString ClockPopup::effectiveRegion() const
{
    if (!region.isEmpty() && region != "auto")
        return news::normalizeLocale(region);
    for (const QString &name : QLocale::system().uiLanguages())
        if (news::hasFeed(name))
            return news::normalizeLocale(name);
    if (news::hasFeed(QLocale::system().name()))
        return news::normalizeLocale(QLocale::system().name());
    return QString::fromLatin1(language(lang()).feedLocale);
}
QString ClockPopup::cachePath() const
{
    const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/luvarek/news/";
    if (customSource())
        return root + "rss-" + QString::fromLatin1(QCryptographicHash::hash(activeSource.toUtf8(), QCryptographicHash::Sha256).toHex()) + ".xml";
    return root + effectiveRegion() + ".xml";
}

void ClockPopup::setNews(bool enabled, const QString &newRegion)
{
    region = newRegion.isEmpty() ? QStringLiteral("auto") : newRegion;
    newsEnabled = enabled;
    syncSources();
}

void ClockPopup::setRssFeeds(bool enabled, const QList<RssFeed> &feeds)
{
    rssEnabled = enabled;
    rssFeeds = cleanRssFeeds(feeds);
    syncSources();
}

void ClockPopup::setNewsSources(bool google, const QString &newRegion, bool rss, const QList<RssFeed> &feeds)
{
    region = newRegion.isEmpty() ? QStringLiteral("auto") : newRegion;
    newsEnabled = google;
    rssEnabled = rss;
    rssFeeds = cleanRssFeeds(feeds);
    syncSources();
}

bool ClockPopup::hasNews() const { return !activeSource.isEmpty(); }
bool ClockPopup::customSource() const { return hasNews() && !activeSource.startsWith("google:"); }

void ClockPopup::cancelRequest()
{
    if (auto *old = reply.data()) {
        reply.clear();
        disconnect(old, nullptr, this, nullptr);
        old->abort();
        old->deleteLater();
    }
    refreshButton->setEnabled(true);
}

void ClockPopup::syncSources()
{
    const QSignalBlocker block(sourceSelector);
    sourceSelector->clear();
    if (newsEnabled)
        sourceSelector->addItem(ltr("Google News"), QStringLiteral("google:") + effectiveRegion());
    if (rssEnabled)
        for (const auto &feed : rssFeeds)
            sourceSelector->addItem(feed.name, feed.url);
    const int previous = sourceSelector->findData(activeSource);
    sourceSelector->setCurrentIndex(previous >= 0 ? previous : (sourceSelector->count() ? 0 : -1));
    sourceSelector->setVisible(rssEnabled && sourceSelector->count() > 0 && !rssFeeds.isEmpty());
    selectSource();
}

void ClockPopup::selectSource()
{
    const auto selected = sourceSelector->currentData().toString();
    if (activeSource != selected) {
        cancelRequest();
        activeSource = selected;
        items.clear();
        index = 0;
        fetched = {};
        status->clear();
        if (hasNews()) loadCache();
    }
    newsFrame->setVisible(hasNews());
    applyTexts();
    if (isVisible() && hasNews()) {
        if (!fetched.isValid() || fetched.secsTo(QDateTime::currentDateTime()) >= (customSource() ? 60 : kRefreshMinutes) * 60)
            refresh();
        autoRefresh.start();
    } else autoRefresh.stop();
    adjustSize();
}

void ClockPopup::setNewsName(const QString &name)
{
    newsName = name.simplified().left(24);
    applyTexts();
}

QString ClockPopup::newsHeader() const
{
    return newsName.isEmpty() ? QStringLiteral("NEWS")
                              : newsName.toUpper() + QStringLiteral("  /  NEWS");
}

void ClockPopup::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setSpacing(7);
    accentBar = new QFrame;
    accentBar->setFixedSize(4, 30);
    accentBar->setAutoFillBackground(true);
    header->addWidget(accentBar);
    auto *titles = new QVBoxLayout;
    titles->setSpacing(0);
    brand = new QLabel;
    brand->setTextFormat(Qt::PlainText);
    QFont bf = font();
    bf.setPointSizeF(font().pointSizeF() * 1.15);
    bf.setWeight(QFont::ExtraBold);
    brand->setFont(bf);
    subtitle = new QLabel;
    QFont sf = font();
    sf.setPointSizeF(font().pointSizeF() * 0.82);
    subtitle->setFont(sf);
    titles->addWidget(brand);
    titles->addWidget(subtitle);
    header->addLayout(titles, 1);
    refreshButton = toolButton(this);
    refreshButton->setIcon(themed("view-refresh-symbolic", "view-refresh"));
    if (refreshButton->icon().isNull())
        refreshButton->setText(QStringLiteral("⟳"));
    connect(refreshButton, &QToolButton::clicked, this, &ClockPopup::refresh);
    header->addWidget(refreshButton);
    settingsButton = toolButton(this);
    settingsButton->setIcon(themed("configure-symbolic", "preferences-system"));
    if (settingsButton->icon().isNull())
        settingsButton->setText(QStringLiteral("⋮"));
    connect(settingsButton, &QToolButton::clicked, this,
            [this]
            {
                hide();
                QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"});
            });
    header->addWidget(settingsButton);
    root->addLayout(header);

    auto *calFrame = new QFrame;
    calFrame->setFrameShape(QFrame::StyledPanel);
    auto *cal = new QVBoxLayout(calFrame);
    cal->setContentsMargins(7, 7, 7, 7);
    cal->setSpacing(4);
    auto *calNav = new QHBoxLayout;
    calNav->setSpacing(5);
    prevMonth = toolButton(calFrame);
    nextMonth = toolButton(calFrame);
    monthLabel = new QLabel;
    QFont mlf = font();
    mlf.setWeight(QFont::Bold);
    monthLabel->setFont(mlf);
    monthLabel->setAlignment(Qt::AlignCenter);
    todayButton = new QPushButton;
    todayButton->setFocusPolicy(Qt::NoFocus);
    todayButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    calNav->addWidget(prevMonth);
    calNav->addWidget(monthLabel, 1);
    calNav->addWidget(todayButton);
    calNav->addWidget(nextMonth);
    cal->addLayout(calNav);
    calendar = new CalendarView(calFrame);
    cal->addWidget(calendar);
    connect(prevMonth, &QToolButton::clicked, this, [this] { stepMonth(-1); });
    connect(nextMonth, &QToolButton::clicked, this, [this] { stepMonth(1); });
    connect(todayButton, &QPushButton::clicked, this, &ClockPopup::goToday);
    connect(calendar, &CalendarView::monthStep, this, &ClockPopup::stepMonth);
    root->addWidget(calFrame);

    auto *nf = new QFrame;
    nf->setFrameShape(QFrame::StyledPanel);
    newsFrame = nf;
    auto *nv = new QVBoxLayout(nf);
    nv->setContentsMargins(8, 8, 8, 8);
    nv->setSpacing(5);
    sourceSelector = new QComboBox(nf);
    sourceSelector->setObjectName("calendarNewsSource");
    sourceSelector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    sourceSelector->setMinimumContentsLength(15);
    sourceSelector->setToolTip(ltr("RSS feeds"));
    nv->addWidget(sourceSelector);
    connect(sourceSelector, &QComboBox::currentIndexChanged, this, &ClockPopup::selectSource);
    headline = new QLabel;
    headline->setTextFormat(Qt::PlainText);
    QFont hf = font();
    hf.setWeight(QFont::DemiBold);
    headline->setFont(hf);
    headline->setWordWrap(true);
    headline->setAlignment(Qt::AlignTop | Qt::AlignLeading);
    headline->setFixedHeight(QFontMetrics(hf).lineSpacing() * 3 + 2);
    headline->setCursor(Qt::PointingHandCursor);
    headline->installEventFilter(this);
    nv->addWidget(headline);
    summary = new QLabel(nf);
    summary->setTextFormat(Qt::PlainText);
    summary->setFont(sf);
    summary->setWordWrap(true);
    summary->setFixedHeight(QFontMetrics(sf).lineSpacing() * 2 + 2);
    summary->hide();
    nv->addWidget(summary);
    meta = new QLabel;
    meta->setTextFormat(Qt::PlainText);
    meta->setFont(sf);
    nv->addWidget(meta);
    status = new QLabel;
    status->setFont(sf);
    status->setWordWrap(true);
    nv->addWidget(status);
    auto *nav = new QHBoxLayout;
    nav->setSpacing(5);
    prevNews = toolButton(nf);
    nextNews = toolButton(nf);
    openButton = toolButton(nf);
    openButton->setIcon(themed("document-open-symbolic", "document-open"));
    counter = new QLabel;
    counter->setFont(sf);
    nav->addWidget(prevNews);
    nav->addWidget(nextNews);
    nav->addWidget(counter, 1);
    nav->addWidget(openButton);
    nv->addLayout(nav);
    connect(prevNews, &QToolButton::clicked, this, [this] { stepNews(-1); });
    connect(nextNews, &QToolButton::clicked, this, [this] { stepNews(1); });
    connect(openButton, &QToolButton::clicked, this, &ClockPopup::openNews);
    root->addWidget(nf);
    // dev29: notifications and Do Not Disturb (no bell in the tray).
    notifications = new NotificationList;
    connect(notifications, &NotificationList::openSettings, this,
            [this]
            {
                hide();
                QProcess::startDetached(luvarek::sibling("luvarek-config"),
                                        {"--page", "notifications"});
            });
    root->addWidget(notifications);
    setFixedWidth(std::max(390, sizeHint().width()));
}

void ClockPopup::applyTexts()
{
    const bool rtl = QString::fromLatin1(language(lang()).code) == "ar";
    setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
    const QIcon back = themed("go-previous-symbolic", "go-previous"),
                forward = themed("go-next-symbolic", "go-next");
    for (auto *b : {prevMonth, prevNews})
    {
        b->setIcon(rtl ? forward : back);
        if (b->icon().isNull())
            b->setText(rtl ? "›" : "‹");
        b->setToolTip(t(S_PREVIOUS));
    }
    for (auto *b : {nextMonth, nextNews})
    {
        b->setIcon(rtl ? back : forward);
        if (b->icon().isNull())
            b->setText(rtl ? "‹" : "›");
        b->setToolTip(t(S_NEXT));
    }
    const QLocale locale = QLocale::system();
    if (hasNews())
    {
        brand->setText(customSource() ? sourceSelector->currentText().left(24).toUpper() : newsHeader());
        subtitle->setText(t(S_LIVE_HEADLINES));
    }
    else
    {
        // Without news the header is today's date, as in other desktops' clocks.
        brand->setText(capitalized(locale.toString(QDate::currentDate(), QLocale::LongFormat)));
        subtitle->clear();
    }
    refreshButton->setVisible(hasNews());
    subtitle->setVisible(hasNews());
    todayButton->setText(t(S_TODAY));
    openButton->setToolTip(t(S_OPEN));
    refreshButton->setToolTip(t(S_REFRESH));
    settingsButton->setToolTip(t(S_SETTINGS));
    const QPalette pal = palette();
    QPalette accent = accentBar->palette();
    accent.setColor(QPalette::Window, pal.color(QPalette::Highlight));
    accentBar->setPalette(accent);
    QPalette bp = brand->palette();
    bp.setColor(QPalette::WindowText, hasNews() ? brandColor() : pal.color(QPalette::WindowText));
    brand->setPalette(bp);
    const QColor fg = pal.color(QPalette::WindowText), bg = pal.color(QPalette::Window);
    for (auto *l : {subtitle, meta, status, counter, summary})
    {
        QPalette lp = l->palette();
        lp.setColor(QPalette::WindowText, faded(fg, 0.68, bg));
        l->setPalette(lp);
    }
    calendar->setCalendarLocale(locale);
    updateCalendar();
    updateNews();
}

QColor ClockPopup::brandColor() const
{
    // The theme's accent, made readable as text on this background (≥ 4.5:1).
    const QColor bg = palette().color(QPalette::Window);
    QColor c = palette().color(QPalette::Highlight);
    for (int i = 0; i < 20 && contrast(c, bg) < 4.5; ++i)
        c = luminance(bg) < 0.2 ? c.lighter(112) : c.darker(112);
    return c;
}

void ClockPopup::updateCalendar()
{
    monthLabel->setText(capitalized(QLocale::system().standaloneMonthName(calendar->month())) +
                        "  " + QString::number(calendar->year()));
}
void ClockPopup::stepMonth(int delta)
{
    const QDate d = QDate(calendar->year(), calendar->month(), 1).addMonths(delta);
    calendar->setMonth(d.year(), d.month());
    updateCalendar();
}
void ClockPopup::goToday()
{
    const QDate today = QDate::currentDate();
    calendar->setMonth(today.year(), today.month());
    updateCalendar();
}

void ClockPopup::updateNews()
{
    prevNews->setEnabled(items.size() > 1);
    nextNews->setEnabled(items.size() > 1);
    if (items.isEmpty())
    {
        headline->setText(reply ? QString() : t(S_NO_NEWS));
        headline->setToolTip({});
        summary->clear();
        summary->hide();
        meta->clear();
        counter->clear();
        openButton->setEnabled(false);
        return;
    }
    index = std::clamp(index, 0, int(items.size()) - 1);
    const auto &it = items.at(index);
    const int width = headline->contentsRect().width() > 0 ? headline->contentsRect().width()
                                                           : this->width() - 40;
    headline->setText(elideLines(it.title, headline->font(), width, 3));
    headline->setToolTip(it.title.toHtmlEscaped());
    const auto description = customSource() ? QTextDocumentFragment::fromHtml(it.description).toPlainText().simplified() : QString();
    summary->setText(elideLines(description, summary->font(), width, 2));
    summary->setToolTip(description.toHtmlEscaped());
    summary->setVisible(!description.isEmpty());
    QStringList parts;
    if (!it.source.isEmpty())
        parts << t(S_SOURCE) + ": " + it.source;
    if (it.published.isValid())
        parts << QLocale::system().toString(it.published.toLocalTime(),
                                            QStringLiteral("d MMM, HH:mm"));
    meta->setText(parts.join(QStringLiteral("  ·  ")));
    counter->setText(t(S_HEADLINE_OF).arg(index + 1).arg(items.size()));
    openButton->setEnabled(!it.link.isEmpty());
}
void ClockPopup::stepNews(int delta)
{
    if (items.isEmpty())
        return;
    index = (index + delta + int(items.size())) % int(items.size());
    updateNews();
}
void ClockPopup::openNews()
{
    if (items.isEmpty() || items.at(index).link.isEmpty())
        return;
    const QUrl url(items.at(index).link);
    hide();
    if (!QDesktopServices::openUrl(url))
        std::cerr << "luvarek-panel: cannot open " << qPrintable(url.toString()) << "\n";
}

bool ClockPopup::loadCache()
{
    QFile f(cachePath());
    if (!f.open(QIODevice::ReadOnly))
        return false;
    if (f.size() > kMaxFeedBytes) return false;
    const auto result = news::parseFeed(f.read(kMaxFeedBytes));
    if (!result.error.isEmpty())
        return false;
    items = result.items;
    index = 0;
    fetched = QFileInfo(f).lastModified();
    return true;
}

void ClockPopup::refresh()
{
    if (!hasNews() || reply)
        return;
    status->setText(t(S_LOADING));
    if (!customSource() && !feedFile.isEmpty())
    {
        QFile f(feedFile);
        const auto result = f.open(QIODevice::ReadOnly) ? news::parseFeed(f.read(kMaxFeedBytes))
                                                        : news::FeedResult{{}, f.errorString()};
        if (!result.error.isEmpty())
        {
            status->setText(items.isEmpty() ? t(S_FAILED) : t(S_OFFLINE));
            updateNews();
            return;
        }
        items = result.items;
        index = 0;
        fetched = QDateTime::currentDateTime();
        status->clear();
        updateNews();
        return;
    }
    refreshButton->setEnabled(false);
    QNetworkRequest request{QUrl(customSource() ? activeSource : news::feedUrlForLocale(effectiveRegion()))};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Luvarek-Panel"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(5);
    request.setTransferTimeout(15000);
    reply = network->get(request);
    connect(reply.data(), &QNetworkReply::finished, this, [this, r = reply.data()] { finished(r); });
    connect(reply, &QNetworkReply::downloadProgress, reply,
            [r = reply.data()](qint64 received, qint64)
            {
                if (received > kMaxFeedBytes)
                    r->abort();
            });
    updateNews();
}

void ClockPopup::finished(QNetworkReply *r)
{
    r->deleteLater();
    if (reply.data() != r) return;
    reply.clear();
    refreshButton->setEnabled(true);
    const int http = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray data;
    QString error;
    if (r->error() != QNetworkReply::NoError)
        error = r->errorString();
    else if (http >= 400)
        error = QStringLiteral("HTTP %1").arg(http);
    else
        data = r->read(kMaxFeedBytes + 1);
    if (data.size() > kMaxFeedBytes) error = QStringLiteral("RSS feed too large");
    news::FeedResult result;
    if (error.isEmpty())
    {
        result = news::parseFeed(data);
        error = result.error;
    }
    if (!error.isEmpty())
    {
        std::cerr << "luvarek-panel: news: " << qPrintable(error) << "\n";
        status->setText(items.isEmpty() ? t(S_FAILED) : t(S_OFFLINE));
        updateNews();
        return;
    }
    items = result.items;
    index = 0;
    fetched = QDateTime::currentDateTime();
    status->clear();
    updateNews();
    const QString path = cachePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile cache(path);
    if (cache.open(QIODevice::WriteOnly))
    {
        cache.write(data);
        cache.commit();
    }
}

QRect ClockPopup::placement(const QSize &size, const QRect &clock, bool panelOnTop,
                            const QRect &screen)
{
    // Right edges aligned with the clock (left edges for right-to-left languages
    // would mirror this; the clock sits at the panel's end either way).
    int x = clock.right() - size.width() + 1;
    int y = panelOnTop ? clock.bottom() + 1 + kGap : clock.top() - size.height() - kGap;
    x = std::clamp(x, screen.left() + kGap,
                   std::max(screen.left() + kGap, screen.right() - size.width() - kGap + 1));
    y = std::clamp(y, screen.top(), std::max(screen.top(), screen.bottom() - size.height() + 1));
    return {QPoint(x, y), size};
}

void ClockPopup::showAt(const QRect &clock, bool panelOnTop)
{
    goToday();
    applyTexts();
    notifications->refresh();
    if (hasNews())
    {
        if (items.isEmpty())
            loadCache();
        updateNews();
        if (!fetched.isValid() ||
            fetched.secsTo(QDateTime::currentDateTime()) >= (customSource() ? 60 : kRefreshMinutes) * 60)
            refresh();
        else
            status->clear();
        autoRefresh.start();
    }
    anchorClock = clock;
    anchorTop = panelOnTop;
    notifications->setMaxShown(NotificationList::Shown);
    ensurePolished();
    for (auto *w : findChildren<QWidget *>())
        w->ensurePolished(); // style-sheet fonts change the heights we measure
    fit();
    show();
    activateWindow();
}

void ClockPopup::fit()
{
    fitQueued = false;
    QScreen *screen = QGuiApplication::screenAt(anchorClock.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    // The whole screen, not the work area: the panel's own strut is what we sit next to.
    const QRect area = screen ? screen->geometry() : QRect(QPoint(0, 0), size());
    // dev29: never cover the panel. On short screens show fewer notifications (the rest are
    // one click away in "See all").
    const int room = anchorTop ? area.bottom() - anchorClock.bottom() - 2 * kGap
                               : anchorClock.top() - area.top() - 2 * kGap;
    layout()->activate();
    while (notifications->maxShown() > 0 && sizeHint().height() > room)
    {
        notifications->setMaxShown(notifications->maxShown() - 1);
        layout()->activate();
    }
    adjustSize();
    const QRect want = placement(size(), anchorClock, anchorTop, area);
    if (want != geometry())
        setGeometry(want);
}

void ClockPopup::resizeEvent(QResizeEvent *e)
{
    QFrame::resizeEvent(e);
    if (isVisible() && !fitQueued && anchorClock.isValid())
    {
        fitQueued = true;
        QTimer::singleShot(0, this, [this] { fit(); });
    }
}

bool ClockPopup::justClosed() const
{
    return closedAt.isValid() && closedAt.elapsed() < 300;
}

void ClockPopup::hideEvent(QHideEvent *e)
{
    autoRefresh.stop();
    closedAt.start();
    QFrame::hideEvent(e);
}

void ClockPopup::keyPressEvent(QKeyEvent *e)
{
    const bool rtl = layoutDirection() == Qt::RightToLeft;
    switch (e->key())
    {
    case Qt::Key_Left:
        stepNews(rtl ? 1 : -1);
        return;
    case Qt::Key_Right:
        stepNews(rtl ? -1 : 1);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        openNews();
        return;
    case Qt::Key_F5:
        refresh();
        return;
    case Qt::Key_PageUp:
        stepMonth(-1);
        return;
    case Qt::Key_PageDown:
        stepMonth(1);
        return;
    case Qt::Key_Home:
        goToday();
        return;
    default:
        QFrame::keyPressEvent(e); // Esc closes the popup
    }
}

void ClockPopup::changeEvent(QEvent *e)
{
    if ((e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange) && brand)
        applyTexts();
    QFrame::changeEvent(e);
}

bool ClockPopup::eventFilter(QObject *o, QEvent *e)
{
    if (o == headline)
    {
        if (e->type() == QEvent::MouseButtonRelease)
        {
            openNews();
            return true;
        }
        if (e->type() == QEvent::Wheel)
        {
            const int dy = static_cast<QWheelEvent *>(e)->angleDelta().y();
            if (dy != 0)
                stepNews(dy > 0 ? -1 : 1);
            return true;
        }
    }
    return QFrame::eventFilter(o, e);
}
} // namespace luvarek
