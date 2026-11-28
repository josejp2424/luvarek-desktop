// SPDX-License-Identifier: GPL-3.0-or-later
#include "clipboardapplet.hpp"
#include "../core/i18n.hpp"
#include "core.hpp"
#include "trayapplets.hpp"
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QDateTime>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace luvarek
{
namespace
{
enum
{
    IndexRole = Qt::UserRole + 1
};
} // namespace

QString ClipboardApplet::storePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
           "/luvarek/clipboard.json";
}

ClipboardApplet::ClipboardApplet(QWidget *parent) : QToolButton(parent)
{
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(luvarek::ltr("Clipboard history (Super+V)"));
    setIcon(trayIcon({"edit-paste-symbolic", "edit-paste", "gtk-paste"},
                     palette().color(QPalette::WindowText)));
    if (icon().isNull())
        setText(QStringLiteral("📋"));
    popup = new AppletPopup(this);
    popup->setFixedWidth(380);
    auto *top = new QHBoxLayout;
    auto *title = new QLabel(luvarek::ltr("Clipboard"));
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    top->addWidget(title, 1);
    auto *clear = new QPushButton(luvarek::ltr("Clear"));
    clear->setToolTip(luvarek::ltr("Clear the history (pinned entries stay)"));
    top->addWidget(clear);
    popup->box->addLayout(top);
    search = new QLineEdit;
    search->setPlaceholderText(luvarek::ltr("Search…"));
    search->setClearButtonEnabled(true);
    search->installEventFilter(this);
    popup->box->addWidget(search);
    rows = new QListWidget;
    rows->setMinimumHeight(300);
    rows->setFrameShape(QFrame::NoFrame);
    rows->setWordWrap(true);
    rows->setTextElideMode(Qt::ElideRight);
    rows->setContextMenuPolicy(Qt::NoContextMenu);
    popup->box->addWidget(rows);
    auto *hint = new QLabel(luvarek::ltr("Enter or click: copy · Ctrl+P: pin · Delete: remove"));
    QFont small = hint->font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    hint->setFont(small);
    popup->box->addWidget(hint);
    saveTimer = new QTimer(this);
    saveTimer->setSingleShot(true);
    saveTimer->setInterval(2000);
    connect(saveTimer, &QTimer::timeout, this, [this] { list.save(storePath(), remember); });

    connect(this, &QToolButton::clicked, this,
            [this]
            {
                if (!popup->justClosed())
                    openPopup();
            });
    connect(clear, &QPushButton::clicked, this,
            [this]
            {
                list.clear();
                refill();
                saveSoon();
            });
    connect(search, &QLineEdit::textChanged, this, [this] { refill(); });
    connect(rows, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *i) { use(i->data(IndexRole).toInt()); });
    connect(rows, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *i) { use(i->data(IndexRole).toInt()); });
    // Keys in the search line act on the list.
    struct Keys : QObject
    {
        ClipboardApplet *a;
        explicit Keys(ClipboardApplet *applet) : QObject(applet), a(applet) {}
        bool eventFilter(QObject *, QEvent *e) override
        {
            if (e->type() != QEvent::KeyPress)
                return false;
            auto *k = static_cast<QKeyEvent *>(e);
            auto *rows = a->rows;
            const int row = rows->currentRow();
            auto index = [&]
            { return rows->currentItem() ? rows->currentItem()->data(IndexRole).toInt() : -1; };
            if (k->key() == Qt::Key_Down || k->key() == Qt::Key_Up)
            {
                if (rows->count())
                    rows->setCurrentRow(std::clamp(row + (k->key() == Qt::Key_Down ? 1 : -1), 0,
                                                   rows->count() - 1));
                return true;
            }
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter)
            {
                if (index() >= 0)
                    a->use(index());
                return true;
            }
            if (k->key() == Qt::Key_P && (k->modifiers() & Qt::ControlModifier) && index() >= 0)
            {
                const int i = index();
                a->list.pin(i, !a->list.entries()[i].pinned);
                a->refill();
                a->saveSoon();
                return true;
            }
            if (k->key() == Qt::Key_Delete && index() >= 0)
            {
                a->list.remove(index());
                a->refill();
                a->rows->setCurrentRow(std::min(row, a->rows->count() - 1));
                a->saveSoon();
                return true;
            }
            return false;
        }
    };
    search->removeEventFilter(this);
    search->installEventFilter(new Keys(this));

    list.load(storePath());
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this] { changed(); });
}

ClipboardApplet::~ClipboardApplet()
{
    if (saveTimer->isActive())
        list.save(storePath(), remember);
}

void ClipboardApplet::setOptions(bool on, int size, bool keep)
{
    enabled = on;
    remember = keep;
    list.setLimit(size);
    setVisible(on);
    saveSoon();
}

void ClipboardApplet::forget()
{
    saveTimer->stop();
    list.clearAll();
    if (popup->isVisible())
        refill();
    QFile::remove(storePath());
}

void ClipboardApplet::saveSoon()
{
    saveTimer->start();
}

void ClipboardApplet::changed()
{
    if (!enabled || ownChange)
        return;
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data || data->formats().isEmpty())
    {
        // The program that owned the copy closed: keep the copy alive with the last entry.
        if (!list.entries().isEmpty() && !list.entries().first().isImage())
        {
            ownChange = true;
            QGuiApplication::clipboard()->setText(list.entries().first().text);
            ownChange = false;
        }
        return;
    }
    // Password managers mark their copies: those are never kept.
    if (data->data("x-kde-passwordManagerHint") == "secret")
        return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    bool added = false;
    if (data->hasImage() && !data->hasText())
        added = list.addImage(qvariant_cast<QImage>(data->imageData()), now);
    else if (data->hasText())
        added = list.addText(data->text(), now);
    if (added)
    {
        if (popup->isVisible())
            refill();
        saveSoon();
    }
}

void ClipboardApplet::refill()
{
    rows->clear();
    const auto &entries = list.entries();
    for (int i : list.search(search->text()))
    {
        const auto &e = entries[i];
        auto *item = new QListWidgetItem(rows);
        item->setData(IndexRole, i);
        QString text = e.title();
        if (e.isImage())
        {
            item->setIcon(QIcon(QPixmap::fromImage(
                e.image.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
            text = luvarek::ltr("Image ") + text;
        }
        item->setText((e.pinned ? QStringLiteral("📌 ") : QString()) + text);
        item->setToolTip(e.isImage() ? QString() : e.text.left(2000));
    }
    if (!rows->count())
    {
        auto *item = new QListWidgetItem(
            entries.isEmpty() ? luvarek::ltr("Nothing copied yet.")
                              : luvarek::ltr("Nothing matches."),
            rows);
        item->setFlags(Qt::NoItemFlags);
        item->setData(IndexRole, -1);
    }
    else
        rows->setCurrentRow(0);
}

void ClipboardApplet::use(int index)
{
    if (index < 0 || index >= list.entries().size())
        return;
    const auto e = list.entries()[index];
    ownChange = true;
    if (e.isImage())
        QGuiApplication::clipboard()->setImage(e.image);
    else
        QGuiApplication::clipboard()->setText(e.text);
    ownChange = false;
    // Used again: it goes to the top.
    if (e.isImage())
        list.addImage(e.image, QDateTime::currentSecsSinceEpoch());
    else
        list.addText(e.text, QDateTime::currentSecsSinceEpoch());
    saveSoon();
    popup->hide();
}

void ClipboardApplet::openPopup()
{
    search->clear();
    refill();
    popup->showNextTo(this, panelOnTop ? panelOnTop() : false);
    search->setFocus();
}

void ClipboardApplet::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange)
        setIcon(trayIcon({"edit-paste-symbolic", "edit-paste", "gtk-paste"},
                         palette().color(QPalette::WindowText)));
    QToolButton::changeEvent(e);
}
} // namespace luvarek
