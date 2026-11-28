// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: the launcher's sums, conversions, matching and recent files.
#include "launcher.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
using namespace luvarek::launcher;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static bool near(std::optional<double> v, double want)
{
    return v && std::fabs(*v - want) < 1e-9 * std::max(1.0, std::fabs(want));
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    CHECK(near(calculate("2*35"), 70));
    CHECK(near(calculate("= (1+2)^2 / 3"), 3));
    CHECK(near(calculate("2,5*4"), 10));
    CHECK(near(calculate("-3 + 10 % 4"), -1));
    CHECK(near(calculate("sqrt(16)+pi-pi"), 4));
    CHECK(near(calculate("2^3^2"), 512)); // right associative
    CHECK(near(calculate("1e3*2"), 2000));
    CHECK(!calculate("firefox"));
    CHECK(!calculate("42"));        // a bare number is no sum
    CHECK(!calculate("gimp-2.10")); // a program name with a dash
    CHECK(!calculate("(1+2"));
    CHECK(!calculate("1/0")); // not finite
    CHECK(number(0.1 + 0.2) == "0.3" && number(70) == "70" && number(1.0 / 3) == "0.3333333333");
    CHECK(convert("10 km to mi") == QString("10 km = 6.213711922 mi"));
    CHECK(convert("100 f en c") == QString("100 °F = 37.77777778 °C"));
    CHECK(convert("2 GiB a MB") == QString("2 GiB = 2147.483648 MB"));
    CHECK(convert("90 km/h in m/s") == QString("90 km/h = 25 m/s"));
    CHECK(!convert("10 km to kg")); // different kinds
    CHECK(!convert("hola"));
    CHECK(fold("Configuración") == "configuracion");
    // Name first, then words, then the comment; every word has to match.
    const int exact = score("firefox", {"Firefox", "firefox.desktop", "firefox", "Web browser"});
    const int prefix = score("fire", {"Firefox", "", "", ""});
    const int comment = score("browser", {"Firefox", "", "", "Web Browser"});
    CHECK(exact > prefix && prefix > comment && comment > 0);
    CHECK(score("web nav", {"Firefox", "", "", "Web browser"}) == 0);
    CHECK(score("navegador", {"Essora Browser", "", "", "Navegador web"}) > 0);
    bool screens = false;
    for (const auto &p : configPages())
        if (p.id == "displays" && score("resolucion", {p.name, p.keywords}) > 0)
            screens = true;
    CHECK(screens);
    // Recent files: newest first, gone files left out.
    QTemporaryDir dir;
    QFile a(dir.filePath("informe.odt")), b(dir.filePath("foto.png"));
    a.open(QIODevice::WriteOnly);
    b.open(QIODevice::WriteOnly);
    a.close();
    b.close();
    QFile x(dir.filePath("recently-used.xbel"));
    x.open(QIODevice::WriteOnly);
    x.write(QStringLiteral(
                "<?xml version=\"1.0\"?><xbel version=\"1.0\">"
                "<bookmark href=\"file://%1/informe.odt\" modified=\"2026-11-20T10:00:00Z\"/>"
                "<bookmark href=\"file://%1/foto.png\" modified=\"2026-11-25T10:00:00Z\"/>"
                "<bookmark href=\"file://%1/borrado.txt\" modified=\"2026-11-26T10:00:00Z\"/>"
                "<bookmark href=\"https://example.org/\" modified=\"2026-11-26T11:00:00Z\"/>"
                "</xbel>")
                .arg(dir.path())
                .toUtf8());
    x.close();
    const auto r = recentFiles(x.fileName());
    CHECK(r.size() == 2 && r[0].name == "foto.png" && r[1].name == "informe.odt");
    std::cout << "launcher logic OK\n";
    return 0;
}
