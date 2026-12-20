// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.6-dev22: the Donate button of luvarek-about and of Config → About, with the same
// options as Essora Welcome: PayPal in the browser, a PayPal QR code to scan with a
// phone, and the Bitcoin, Ethereum and USDT address.
// The icons and the QR code are in resources/donate (":/luvarek/donate/...").
#pragma once
#include "i18n.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QImage>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPixmap>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace luvarek::donate
{
inline const QString &paypalUrl()
{
    static const QString url = QStringLiteral("https://www.paypal.com/paypalme/essoralinux");
    return url;
}
// One address for the three networks, as in Essora Welcome.
inline const QString &cryptoAddress()
{
    static const QString address = QStringLiteral("0xc1629e776967025E4AA40411f4c0e1B0D2c09FdD");
    return address;
}

// The QR code of paypalUrl(), drawn module by module: resources/donate/paypal-qr.png has
// one pixel per module, so it is scaled by a whole number without smoothing and stays
// sharp at any size and screen scale. Black on white, whatever the theme: scanners need it.
inline QPixmap qrPixmap(int modulePixels, qreal ratio)
{
    const QImage code(QStringLiteral(":/luvarek/donate/paypal-qr.png"));
    if (code.isNull())
        return {};
    const int factor = std::max(1, int(modulePixels * ratio));
    QPixmap pix = QPixmap::fromImage(code.scaled(code.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation));
    pix.setDevicePixelRatio(factor / qreal(std::max(1, modulePixels)));
    return pix;
}

inline void showQr(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(luvarek::ltr("PayPal QR"));
    auto *box = new QVBoxLayout(&dialog);
    box->setSpacing(10);
    auto *hint = new QLabel(luvarek::ltr("Scan the code with your phone to donate with PayPal."));
    hint->setWordWrap(true);
    hint->setAlignment(Qt::AlignCenter);
    box->addWidget(hint);
    auto *code = new QLabel;
    const qreal ratio = parent && parent->window()->windowHandle() ? parent->window()->windowHandle()->devicePixelRatio()
                                                                   : qApp->devicePixelRatio();
    code->setPixmap(qrPixmap(8, ratio)); // 41 modules × 8 px
    code->setAlignment(Qt::AlignCenter);
    code->setAccessibleName(luvarek::ltr("PayPal QR"));
    box->addWidget(code);
    auto *link = new QLabel(QStringLiteral("<a href=\"%1\">%1</a>").arg(paypalUrl()));
    link->setOpenExternalLinks(true);
    link->setTextInteractionFlags(Qt::TextBrowserInteraction);
    link->setAlignment(Qt::AlignCenter);
    box->addWidget(link);
    auto *buttons = new QDialogButtonBox;
    auto *open = buttons->addButton(luvarek::ltr("Open link"), QDialogButtonBox::ActionRole);
    auto *copy = buttons->addButton(luvarek::ltr("Copy"), QDialogButtonBox::ActionRole);
    auto *close = buttons->addButton(luvarek::ltr("Close"), QDialogButtonBox::RejectRole);
    close->setDefault(true);
    box->addWidget(buttons);
    QObject::connect(open, &QPushButton::clicked, &dialog, [] { QDesktopServices::openUrl(QUrl(paypalUrl())); });
    QObject::connect(copy, &QPushButton::clicked, &dialog, [hint]
                     {
                         QApplication::clipboard()->setText(paypalUrl());
                         hint->setText(luvarek::ltr("Copied to clipboard"));
                     });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}

inline void showAddress(QWidget *parent, const QString &title, const QString &network, const QIcon &icon)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *box = new QVBoxLayout(&dialog);
    auto *head = new QHBoxLayout;
    auto *mark = new QLabel;
    mark->setPixmap(icon.pixmap(32, 32));
    head->addWidget(mark);
    auto *name = new QLabel(title);
    QFont f = name->font();
    f.setBold(true);
    name->setFont(f);
    head->addWidget(name, 1);
    box->addLayout(head);
    auto *address = new QLineEdit(cryptoAddress());
    address->setReadOnly(true);
    address->setMinimumWidth(address->fontMetrics().horizontalAdvance(cryptoAddress()) + 24);
    address->selectAll();
    box->addWidget(address);
    box->addWidget(new QLabel(luvarek::ltr("Network: %1").arg(network)));
    auto *status = new QLabel;
    box->addWidget(status);
    auto *buttons = new QDialogButtonBox;
    auto *copy = buttons->addButton(luvarek::ltr("Copy"), QDialogButtonBox::ActionRole);
    buttons->addButton(luvarek::ltr("Close"), QDialogButtonBox::RejectRole)->setDefault(true);
    box->addWidget(buttons);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [address, status]
                     {
                         QApplication::clipboard()->setText(cryptoAddress());
                         address->selectAll();
                         status->setText(luvarek::ltr("Copied to clipboard"));
                     });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}

// "Donate" with a menu of the ways to support Essora.
inline QPushButton *button(QWidget *parent = nullptr)
{
    auto *b = new QPushButton(QIcon::fromTheme(QStringLiteral("emblem-favorite")), luvarek::ltr("Donate"), parent);
    b->setObjectName(QStringLiteral("donate"));
    b->setToolTip(luvarek::ltr("Support Essora"));
    auto *menu = new QMenu(b);
    const QIcon paypal(QStringLiteral(":/luvarek/donate/paypal.png"));
    menu->addAction(paypal, luvarek::ltr("PayPal (open in browser)"), b,
                    [] { QDesktopServices::openUrl(QUrl(paypalUrl())); });
    menu->addAction(paypal, luvarek::ltr("PayPal QR"), b, [b] { showQr(b->window()); });
    menu->addSeparator();
    struct Coin
    {
        const char *name, *network, *icon;
    };
    // Same networks as Essora Welcome.
    for (const Coin &c : {Coin{"Bitcoin", "BEP20", ":/luvarek/donate/bitcoin.png"},
                          Coin{"Ethereum", "ERC20", ":/luvarek/donate/ethereum.png"},
                          Coin{"USDT", "BEP20", ":/luvarek/donate/usdt.png"}})
    {
        const QIcon icon{QString::fromLatin1(c.icon)};
        const QString name = QString::fromLatin1(c.name), network = QString::fromLatin1(c.network);
        menu->addAction(icon, name, b, [b, name, network, icon] { showAddress(b->window(), name, network, icon); });
    }
    b->setMenu(menu);
    return b;
}
} // namespace luvarek::donate
