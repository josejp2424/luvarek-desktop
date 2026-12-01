// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek Video Narrator — punto de entrada
#include "MainWindow.h"
#include "StudioSupport.h"
#include "appearance.hpp"
#include "core.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QNetworkProxyFactory>
#include <QTranslator>
#include <QTimer>

#ifndef LUVAREK_NARRATOR_VERSION
#define LUVAREK_NARRATOR_VERSION "0.3.4"
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    luvarek::setupApplication();
    luvarek::installAppearance(app);
    NarratorStudio::initialize();
    QApplication::setApplicationName(QStringLiteral("luvarek-narrator"));
    QApplication::setOrganizationName(QStringLiteral("essora"));
    QApplication::setApplicationDisplayName(QStringLiteral("Luvarek Video Narrator"));
    QApplication::setApplicationVersion(QStringLiteral(LUVAREK_NARRATOR_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("luvarek-narrator"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("luvarek-narrator"),
                                                 QIcon(QStringLiteral(":/luvarek-narrator.svg"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Narración por voz sincronizada para videos"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("archivo"),
                                 QStringLiteral("Video, proyecto .json o guion .srt a abrir"),
                                 QStringLiteral("[archivo…]"));
    parser.process(app);

    MainWindow w;
    w.show();
    QTimer::singleShot(0, &w, [&w] { NarratorStudio::checkEdge(&w); });

    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty()) {
        QTimer::singleShot(0, &w, [&w, files]() {
            for (const QString &f : files)
                w.openPath(f);
        });
    }
    return app.exec();
}
