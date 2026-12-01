// SPDX-License-Identifier: GPL-3.0-or-later
#include "StudioSupport.h"
#include "TtsService.h"
#include "i18n.hpp"
#include <QApplication>
#include <QDir>
#include <QLocale>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QNetworkProxyFactory>
#include <QTranslator>
#include <QResource>
#include <QTimer>

static void initNarratorResources() { Q_INIT_RESOURCE(resources); }

void NarratorStudio::initialize()
{
    static bool initialized = false;
    if (initialized) return;
    initialized = true;
    initNarratorResources();
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    auto *qt = new QTranslator(qApp);
    if (qt->load(QLocale::system(), QStringLiteral("qtbase"), QStringLiteral("_"),
                 QLibraryInfo::path(QLibraryInfo::TranslationsPath))) qApp->installTranslator(qt);
    else delete qt;
    const QStringList dirs{qEnvironmentVariable("LUVAREK_TRANSLATIONS"),
        QCoreApplication::applicationDirPath() + "/translations",
        QCoreApplication::applicationDirPath() + "/../share/luvarek/translations",
        QStringLiteral("/usr/share/luvarek/translations")};
    auto load = [&](const QString &code) {
        auto *tr = new QTranslator(qApp);
        for (const auto &dir : dirs) {
            if (!dir.isEmpty() && tr->load("narrator_" + code, dir)) {
                qApp->installTranslator(tr); return;
            }
        }
        delete tr;
    };
    QString lang = qEnvironmentVariable("LANGUAGE").section(':',0,0);
    if (lang.isEmpty()) lang = QLocale::system().name();
    lang = lang.section('.',0,0).section('_',0,0).section('-',0,0);
    if (lang != "es") load("en"); // original strings are Spanish
    if (lang != "en" && lang != "C") load(lang);
}

void NarratorStudio::checkEdge(QWidget *parent)
{
    QString hint;
    if (TtsService::engineAvailable(QStringLiteral("edge"), &hint)) return;
    auto *box = new QMessageBox(QMessageBox::Information, luvarek::ltr("Optional voice engine"),
        hint, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->show();
}
