// SPDX-License-Identifier: GPL-3.0-or-later
// dev27-fix2: a running program follows the theme in desktop.conf without a restart, both
// Luvarek's own programs (installAppearance) and others with the session style.
#include "appearance.hpp"
#include "inheritedpalette.hpp"
#include "appearance-test-env.hpp"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSaveFile>
#include <QStyleFactory>
#include <QStyle>
#include <QTemporaryDir>
#include <iostream>
static bool waitFor(const QColor &window)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 4000)
    {
        QApplication::processEvents(QEventLoop::AllEvents, 50);
        if (qApp->palette().color(QPalette::Window) == window)
            return true;
    }
    std::cerr << "palette is " << qApp->palette().color(QPalette::Window).name().toStdString()
              << ", expected " << window.name().toStdString() << "\n";
    return false;
}
static void writeTheme(const QString &dir, const char *id, const char *window)
{
    QDir().mkpath(dir);
    QSaveFile f(dir + "/" + id + ".json"); // atomic, like the real writers
    f.open(QIODevice::WriteOnly);
    f.write(
        QStringLiteral(
            R"({"format":1,"id":"%1","name":"%1","palette":{"Window":"%2","WindowText":"#ffffff","Base":"#101010","Text":"#eeeeee","Button":"#222222","ButtonText":"#dddddd","Highlight":"#448877","HighlightedText":"#ffffff"}})")
            .arg(id, window)
            .toUtf8());
    f.commit();
}
int main(int argc, char **argv)
{
    QTemporaryDir temp;
    if (!temp.isValid())
        return 10;
    isolateAppearanceTest(temp);
    const QString themes = temp.path() + "/luvarek/themes/qt";
    writeTheme(themes, "uno", "#112233");
    luvarek::setAppearance("external:uno");
    QApplication app(argc, argv);
    useBuiltAppearancePlugin();
    if (argc > 1 && QByteArray(argv[1]) == "--root-snapshot") {
        // Exercise an already-running follower, then the style loaded by ROX.
        luvarek::installAppearance(app);
        if (!waitFor(QColor("#112233"))) return 1;
        QPalette expected;
        expected.setColor(QPalette::Window, QColor("#192837"));
        expected.setColor(QPalette::Disabled, QPalette::Text, QColor("#778899"));
        const auto encoded = luvarek::snapshot::encode(expected);
        QPalette decoded;
        if (!luvarek::snapshot::apply(decoded, encoded) || decoded.color(QPalette::Window) != QColor("#192837") ||
            decoded.color(QPalette::Disabled, QPalette::Text) != QColor("#778899")) return 6;
        if (luvarek::snapshot::apply(decoded, QStringLiteral("invalid"))) return 7;
        qputenv("ROX_QT_THEME_PALETTE", encoded.toUtf8());
        if (geteuid() != 0) {
            if (luvarek::hasInheritedRootPalette()) return 8;
            luvarek::setAppearance("outline");
            return waitFor(QColor("#1b202c")) ? 0 : 8;
        }
        auto *style = QStyleFactory::create("Luvarek-Outline");
        if (!style) return 2;
        if (style->standardPalette().color(QPalette::Window) != QColor("#192837")) { delete style; return 11; }
        app.setStyle(style); app.setPalette(decoded);
        luvarek::setAppearance("outline");
        QElapsedTimer timer; timer.start();
        while (timer.elapsed() < 1000) {
            app.processEvents();
            const auto actual = app.palette();
            for (const auto group : luvarek::snapshot::groups)
                for (const auto role : luvarek::snapshot::roles)
                    if (actual.color(group, role) != decoded.color(group, role)) {
                        std::cerr << "root palette changed: group " << int(group) << ", role " << int(role)
                                  << ", actual " << actual.color(group, role).name().toStdString()
                                  << ", expected " << decoded.color(group, role).name().toStdString() << "\n";
                        return 9;
                    }
        }
        // A malformed snapshot must not grant the root-palette override.
        qputenv("ROX_QT_THEME_PALETTE", "invalid");
        if (luvarek::hasInheritedRootPalette()) return 10;
        return 0;
    }
    if (argc > 1 && QByteArray(argv[1]) == "--style")
    {
        // Another program in the session: QT_STYLE_OVERRIDE=Luvarek-Outline from the login.
        auto *style = QStyleFactory::create("Luvarek-Outline");
        if (!style)
            return 2;
        app.setStyle(style);
    }
    else
        luvarek::installAppearance(app);
    if (!waitFor(QColor("#112233")))
        return 1;
    // A global theme is applied: new theme file, then desktop.conf (both atomic).
    writeTheme(themes, "dos", "#334455");
    luvarek::setAppearance("external:dos");
    if (!waitFor(QColor("#334455")))
        return 3;
    // The same theme edited in place (re-applied with other colours).
    writeTheme(themes, "dos", "#556677");
    if (!waitFor(QColor("#556677")))
        return 4;
    // Back to a built-in theme.
    luvarek::setAppearance("outline");
    if (!waitFor(QColor("#1b202c")))
        return 5;
    std::cout << "appearance follows desktop.conf\n";
    return 0;
}
