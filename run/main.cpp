// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: the launcher (Alt+Space, Alt+F2). One line to find programs, recent files and
// Config pages, do sums and unit conversions, or run a command.
#include "appearance.hpp"
#include "../core/i18n.hpp"
#include "catalog.hpp"
#include "core.hpp"
#include "launcher.hpp"
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QFileIconProvider>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLocale>
#include <QPainter>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <iostream>
#include <unistd.h>

namespace
{
namespace L = luvarek::launcher;
enum Role
{
    SubtitleRole = Qt::UserRole + 1,
    KindRole,
    DataRole
};
enum class Kind
{
    App,
    Copy,
    Config,
    File,
    Command
};
struct Result
{
    Kind kind;
    QString title, subtitle, data;
    QIcon icon;
    int score = 0;
};

// Title on top, what it is underneath, smaller.
class Delegate : public QStyledItemDelegate
{
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return QSize(option.rect.width(), option.fontMetrics.height() * 2 + 18);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        p->save();
        const bool selected = option.state & QStyle::State_Selected;
        const auto &pal = option.palette;
        if (selected)
        {
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(pal.color(QPalette::Highlight));
            p->drawRoundedRect(option.rect.adjusted(4, 2, -4, -2), 7, 7);
        }
        const int icon = option.rect.height() - 16;
        const QRect iconRect(option.rect.left() + 14, option.rect.top() + 8, icon, icon);
        index.data(Qt::DecorationRole).value<QIcon>().paint(p, iconRect);
        const QRect text = option.rect.adjusted(icon + 28, 6, -12, -6);
        QFont f = option.font;
        f.setPointSizeF(f.pointSizeF() * 1.08);
        p->setFont(f);
        p->setPen(pal.color(selected ? QPalette::HighlightedText : QPalette::Text));
        p->drawText(
            text, Qt::AlignLeft | Qt::AlignTop,
            QFontMetrics(f).elidedText(index.data().toString(), Qt::ElideRight, text.width()));
        QFont small = option.font;
        small.setPointSizeF(small.pointSizeF() * 0.9);
        p->setFont(small);
        QColor dim = pal.color(selected ? QPalette::HighlightedText : QPalette::Text);
        dim.setAlphaF(0.7);
        p->setPen(dim);
        p->drawText(text, Qt::AlignLeft | Qt::AlignBottom,
                    QFontMetrics(small).elidedText(index.data(SubtitleRole).toString(),
                                                   Qt::ElideMiddle, text.width()));
        p->restore();
    }
};

class Launcher : public QWidget
{
  public:
    Launcher()
    {
        setWindowTitle(luvarek::ltr("Launcher"));
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground, false);
        auto *box = new QVBoxLayout(this);
        box->setContentsMargins(12, 12, 12, 12);
        box->setSpacing(8);
        edit = new QLineEdit;
        edit->setPlaceholderText(
            luvarek::ltr("Search programs, files, settings… or type a sum or a command"));
        edit->setClearButtonEnabled(true);
        QFont f = edit->font();
        f.setPointSizeF(f.pointSizeF() * 1.35);
        edit->setFont(f);
        edit->setMinimumHeight(44);
        edit->installEventFilter(this);
        box->addWidget(edit);
        list = new QListWidget;
        list->setItemDelegate(new Delegate(list));
        list->setFrameShape(QFrame::NoFrame);
        list->setUniformItemSizes(true);
        list->setFocusPolicy(Qt::NoFocus);
        list->hide();
        box->addWidget(list);
        linger.setSingleShot(true);
        connect(&linger, &QTimer::timeout, qApp, &QApplication::quit);
        connect(edit, &QLineEdit::textChanged, this, [this] { search(); });
        connect(list, &QListWidget::itemActivated, this,
                [this](QListWidgetItem *i) { activate(i); });
        connect(list, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) { activate(i); });
        setFixedWidth(680);
        setObjectName("launcher");
        setAttribute(Qt::WA_StyledBackground);
        const QColor bg = palette().color(QPalette::Window),
                     edge = palette().color(QPalette::Highlight);
        setStyleSheet(QStringLiteral("QWidget#launcher{background:%1;border:2px solid %2;}"
                                     "QListWidget{background:transparent;}")
                          .arg(bg.name(), edge.name()));
    }
        // dev30: the overview hands over what was typed when no window matched it.
    void setText(const QString &text)
    {
        edit->setText(text);
        edit->end(false);
    }
    void present()
    {
        linger.stop();
        auto *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        adjustSize();
        if (screen)
        {
            const QRect a = screen->availableGeometry();
            anchor = QPoint(a.center().x() - width() / 2, a.top() + a.height() / 5);
            move(anchor);
        }
        show();
        raise();
        activateWindow();
        edit->setFocus();
        // The program list is read after the window is up, so it opens at once.
        if (!scanned)
            QTimer::singleShot(0, this,
                               [this]
                               {
                                   apps = luvarek::menu::scan();
                                   recent =
                                       L::recentFiles(QStandardPaths::writableLocation(
                                                          QStandardPaths::GenericDataLocation) +
                                                      "/recently-used.xbel");
                                   scanned = true;
                                   search();
                               });
    }
    // For tests: the results for a query, one per line.
    QStringList resultsFor(const QString &query)
    {
        apps = luvarek::menu::scan();
        scanned = true;
        edit->setText(query);
        QStringList out;
        for (int i = 0; i < list->count(); ++i)
            out << list->item(i)->text() + " | " + list->item(i)->data(SubtitleRole).toString();
        return out;
    }

  protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == edit && e->type() == QEvent::KeyPress)
        {
            auto *k = static_cast<QKeyEvent *>(e);
            const int row = list->currentRow();
            switch (k->key())
            {
            case Qt::Key_Escape:
                finish();
                return true;
            case Qt::Key_Down:
                if (list->count())
                    list->setCurrentRow((row + 1) % list->count());
                return true;
            case Qt::Key_Up:
                if (list->count())
                    list->setCurrentRow(row <= 0 ? list->count() - 1 : row - 1);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                if (auto *i = list->currentItem())
                    activate(i);
                return true;
            default:
                break;
            }
        }
        return QWidget::eventFilter(o, e);
    }
    void changeEvent(QEvent *e) override
    {
        // Like a popup: clicking elsewhere closes it.
        if (e->type() == QEvent::ActivationChange && !isActiveWindow() && isVisible() &&
            !testAttribute(Qt::WA_DontShowOnScreen))
            QTimer::singleShot(150, this,
                               [this]
                               {
                                   if (!isActiveWindow())
                                       finish();
                               });
        QWidget::changeEvent(e);
    }

  private:
    QLineEdit *edit;
    QListWidget *list;
    QList<luvarek::menu::App> apps;
    QList<L::Recent> recent;
    bool scanned = false;
    QFileIconProvider files;
    // After a copy the window hides but the program waits, as the clipboard owner.
    QTimer linger;
    QPoint anchor;

    void search()
    {
        const QString q = edit->text().trimmed();
        QList<Result> results;
        if (!q.isEmpty())
        {
            if (const auto v = L::calculate(q))
                results << Result{Kind::Copy,
                                  "= " + L::number(*v),
                                  luvarek::ltr("Result — Enter copies it"),
                                  L::number(*v),
                                  QIcon::fromTheme("accessories-calculator"),
                                  1000};
            if (const auto c = L::convert(q))
                results << Result{Kind::Copy,
                                  *c,
                                  luvarek::ltr("Conversion — Enter copies the result"),
                                  c->section(" = ", 1).section(' ', 0, 0),
                                  QIcon::fromTheme("accessories-calculator"),
                                  1000};
            for (const auto &a : apps)
            {
                const int s = L::score(q, {a.name, a.id, a.exec.section(' ', 0, 0).section('/', -1),
                                           a.comment, a.categories.join(' ')});
                if (s)
                    results << Result{Kind::App,
                                      a.name,
                                      a.comment.isEmpty() ? luvarek::ltr("Program") : a.comment,
                                      a.id,
                                      luvarek::menu::icon(a.icon),
                                      300 + s};
            }
            for (const auto &p : L::configPages())
            {
                const int s = L::score(q, {p.name, p.keywords});
                if (s)
                    results << Result{Kind::Config,
                                      p.name,
                                      luvarek::ltr("Luvarek settings"),
                                      p.id,
                                      QIcon::fromTheme("preferences-system"),
                                      200 + s};
            }
            for (const auto &r : recent)
            {
                const int s = L::score(q, {r.name, r.path});
                if (s)
                    results << Result{
                        Kind::File,
                        r.name,
                        QDir::toNativeSeparators(r.path).replace(QDir::homePath(), "~"),
                        r.path,
                        files.icon(QFileInfo(r.path)),
                        100 + s};
            }
            std::stable_sort(results.begin(), results.end(),
                             [](const Result &a, const Result &b) { return a.score > b.score; });
            // At most 8 programs, 3 settings and 4 files, so each kind keeps a place.
            int apps = 0, config = 0, filesShown = 0;
            QList<Result> kept;
            for (const auto &r : results)
            {
                if ((r.kind == Kind::App && ++apps > 8) ||
                    (r.kind == Kind::Config && ++config > 3) ||
                    (r.kind == Kind::File && ++filesShown > 4))
                    continue;
                kept << r;
            }
            results = kept;
            results << Result{Kind::Command,
                              luvarek::ltr("Run “%1”").arg(q),
                              luvarek::ltr("Command"),
                              q,
                              QIcon::fromTheme("utilities-terminal"),
                              0};
        }
        list->clear();
        for (const auto &r : results)
        {
            auto *item = new QListWidgetItem(r.icon, r.title, list);
            item->setData(SubtitleRole, r.subtitle);
            item->setData(KindRole, int(r.kind));
            item->setData(DataRole, r.data);
        }
        list->setVisible(list->count() > 0);
        if (list->count())
            list->setCurrentRow(0);
        const int rows = std::min(list->count(), 9);
        list->setFixedHeight(rows ? rows * list->sizeHintForRow(0) + 6 : 0);
        adjustSize();
        // Grow downwards from where it opened (a resize alone may let the WM move it).
        if (!anchor.isNull())
            move(anchor);
    }
    void activate(QListWidgetItem *item)
    {
        const auto kind = Kind(item->data(KindRole).toInt());
        const QString data = item->data(DataRole).toString();
        bool ok = true;
        switch (kind)
        {
        case Kind::App:
            ok = false;
            for (const auto &a : apps)
                if (a.id == data)
                {
                    ok = luvarek::menu::launch(a);
                    break;
                }
            break;
        case Kind::Copy:
            QGuiApplication::clipboard()->setText(data);
            break;
        case Kind::Config:
            ok = QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", data});
            break;
        case Kind::File:
            ok = QDesktopServices::openUrl(QUrl::fromLocalFile(data));
            break;
        case Kind::Command:
        {
            auto args = luvarek::commandLine(data);
            if (args.isEmpty())
                return;
            const QString program = args.takeFirst();
            ok = QProcess::startDetached(program, args);
            break;
        }
        }
        if (!ok)
        {
            item->setData(SubtitleRole, luvarek::ltr("Could not be started"));
            list->update();
            return;
        }
        // Copying keeps the window for a moment so the clipboard owner lives on.
        if (kind == Kind::Copy)
        {
            hide();
            linger.start(30000);
        }
        else
            finish();
    }

  public:
    // A Qt::Tool window does not count as the last window: quit by hand.
    void finish()
    {
        hide();
        qApp->quit();
    }
};
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    luvarek::setupApplication();
    luvarek::installAppearance(app);
    const auto args = app.arguments();
    if (args.size() >= 3 && args[1] == "--query")
    {
        // Tests: print what a query finds.
        Launcher l;
        for (const auto &line : l.resultsFor(args[2]))
            std::cout << line.toStdString() << "\n";
        return 0;
    }
        // dev30: `luvarek-run --text WORDS` opens with WORDS already typed.
    QString initial;
    if (const int t = args.indexOf("--text"); t >= 0 && t + 1 < args.size())
        initial = args[t + 1];
    // One launcher: pressing the shortcut again closes it.
    const QString name = QStringLiteral("luvarek-run-%1").arg(getuid());
        {
        QLocalSocket s;
        s.connectToServer(name);
        if (s.waitForConnected(150))
        {
            s.write(initial.isEmpty() ? QByteArray("toggle") : "text\n" + initial.toUtf8());
            s.waitForBytesWritten(150);
            return 0;
        }
    }
    QLocalServer::removeServer(name);
    QLocalServer server;
    server.listen(name);
    Launcher launcher;
    QObject::connect(&server, &QLocalServer::newConnection, &launcher,
                     [&]
                     {
                                                  while (auto *c = server.nextPendingConnection())
                         {
                             QObject::connect(c, &QLocalSocket::disconnected, c,
                                              &QObject::deleteLater);
                             QObject::connect(
                                 c, &QLocalSocket::readyRead, &launcher,
                                 [&launcher, c]
                                 {
                                     const QByteArray m = c->readAll();
                                     if (m.startsWith("text\n"))
                                     {
                                         launcher.present();
                                         launcher.setText(QString::fromUtf8(m.mid(5)));
                                     }
                                     else if (launcher.isVisible())
                                         launcher.finish();
                                     else
                                         launcher.present();
                                 });
                         }
                     });
        launcher.present();
    if (!initial.isEmpty())
        launcher.setText(initial);
    return app.exec();
}
