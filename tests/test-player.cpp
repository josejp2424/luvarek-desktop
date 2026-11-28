// SPDX-License-Identifier: GPL-3.0-or-later
// dev30 test helper: a window that is also an MPRIS media player (for the taskbar preview
// and overview tests). Usage: luvarek-test-player [title] [#rrggbb]
// Prints LUVAREK_TEST_PLAYER <PlayPause|Next|Previous> when a control arrives.
#include <QApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QPainter>
#include <QWidget>
#include <iostream>

class Window : public QWidget
{
  public:
    QColor color;
    QString status = "Playing";
    void changed()
    {
        auto m = QDBusMessage::createSignal("/org/mpris/MediaPlayer2",
                                            "org.freedesktop.DBus.Properties", "PropertiesChanged");
        m << QString("org.mpris.MediaPlayer2.Player") << QVariantMap{{"PlaybackStatus", status}}
          << QStringList();
        QDBusConnection::sessionBus().send(m);
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), color);
        p.setPen(Qt::white);
        QFont f = font();
        f.setPixelSize(28);
        f.setBold(true);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, windowTitle() + "\n" + status);
    }
};
class RootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ entry)
  public:
    explicit RootAdaptor(QObject *o) : QDBusAbstractAdaptor(o) {}
    QString identity() const
    {
        return "Reproductor de prueba";
    }
    QString entry() const
    {
        return "luvarek-test-player";
    }
};
class PlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(bool CanGoNext READ yes)
    Q_PROPERTY(bool CanGoPrevious READ yes)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanControl READ yes)
  public:
    Window *w;
    explicit PlayerAdaptor(Window *window) : QDBusAbstractAdaptor(window), w(window) {}
    QString status() const
    {
        return w->status;
    }
    QVariantMap metadata() const
    {
        return {{"xesam:title", "Zamba de mi esperanza"},
                {"xesam:artist", QStringList{"Intérprete"}}};
    }
    bool yes() const
    {
        return true;
    }
  public slots:
    void PlayPause()
    {
        w->status = w->status == "Playing" ? "Paused" : "Playing";
        w->changed();
        std::cout << "LUVAREK_TEST_PLAYER PlayPause " << w->status.toStdString() << std::endl;
    }
    void Next()
    {
        std::cout << "LUVAREK_TEST_PLAYER Next" << std::endl;
    }
    void Previous()
    {
        std::cout << "LUVAREK_TEST_PLAYER Previous" << std::endl;
    }
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setDesktopFileName("luvarek-test-player");
    Window w;
    w.setWindowTitle(argc > 1 ? QString::fromUtf8(argv[1]) : QString("Reproductor"));
    w.color = QColor(argc > 2 ? argv[2] : "#7b2d8e");
    w.resize(560, 360);
    new RootAdaptor(&w);
    new PlayerAdaptor(&w);
    QDBusConnection::sessionBus().registerObject("/org/mpris/MediaPlayer2", &w);
    QDBusConnection::sessionBus().registerService(
        QString("org.mpris.MediaPlayer2.luvarektest.instance%1")
            .arg(QCoreApplication::applicationPid()));
    w.show();
    std::cout << "LUVAREK_TEST_PLAYER_READY" << std::endl;
    return app.exec();
}
#include "test-player.moc"
