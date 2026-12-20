// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../core/i18n.hpp"
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QTextBrowser>
#include <QTextCursor>
#include <utility>
#include <QUrl>
#include <QVBoxLayout>

namespace luvarek {
inline QWidget *manualPage(QWidget *parent = nullptr)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *row = new QHBoxLayout;
    auto *languages = new QComboBox(page);
    languages->setAccessibleName(ltr("Language"));
    const std::pair<const char *, const char *> entries[] = {
        {"English", "en"}, {"Español", "es"}, {"Português", "pt"}, {"Français", "fr"},
        {"Deutsch", "de"}, {"Italiano", "it"}, {"Català", "ca"}, {"Magyar", "hu"},
        {"Русский", "ru"}, {"العربية", "ar"}, {"日本語", "ja"}, {"中文", "zh"}};
    for (const auto &[name, code] : entries)
        languages->addItem(QString::fromUtf8(name), QString::fromLatin1(code));
    row->addWidget(new QLabel(ltr("Language"), page));
    row->addWidget(languages, 1);
    layout->addLayout(row);
    auto *browser = new QTextBrowser(page);
    browser->setObjectName("userManual");
    browser->setMinimumHeight(360);
    browser->setOpenExternalLinks(false);
    browser->setOpenLinks(false);
    browser->setAccessibleName(ltr("User manual"));
    layout->addWidget(browser, 1);
    auto load = [languages, browser] {
        const auto code = languages->currentData().toString();
        browser->setSource(QUrl(QStringLiteral("qrc:/luvarek/manual/") + code + ".html"));
        browser->moveCursor(QTextCursor::Start);
    };
    // Use exactly the same locale resolution as the rest of Luvarek, not a second policy.
    const auto translation = QFileInfo(installTranslations()).completeBaseName();
    const auto code = translation.section('_', 1, 1);
    const int index = languages->findData(code);
    languages->setCurrentIndex(index < 0 ? 0 : index);
    QObject::connect(languages, qOverload<int>(&QComboBox::currentIndexChanged), page, load);
    load();
    return page;
}
}
