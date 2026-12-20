// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rsssettings.hpp"
#include "i18n.hpp"
#include "switch.hpp"
#include <QtWidgets>
namespace luvarek {
class RssEditor final : public QWidget {
public:
    explicit RssEditor(QWidget *parent = nullptr) : QWidget(parent) {
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        toggle = new Switch(ltr("Enable RSS news"), this);
        toggle->setObjectName("rssEnabled");
        root->addWidget(toggle);
        auto *body = new QWidget(this);
        auto *layout = new QVBoxLayout(body);
        layout->setContentsMargins(0, 0, 0, 0);
        list = new QTreeWidget(body);
        list->setObjectName("rssFeeds");
        list->setHeaderLabels({ltr("Name"), ltr("RSS URL")});
        list->setRootIsDecorated(false);
        list->setSelectionMode(QAbstractItemView::SingleSelection);
        list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        list->setMinimumHeight(100);
        list->setMaximumHeight(160);
        layout->addWidget(list);
        auto *buttons = new QHBoxLayout;
        auto *add = new QPushButton(ltr("Add"));
        auto *change = new QPushButton(ltr("Edit"));
        auto *remove = new QPushButton(ltr("Remove"));
        for (auto *button : {add, change, remove}) buttons->addWidget(button);
        buttons->addStretch();
        layout->addLayout(buttons);
        root->addWidget(body);
        connect(toggle, &QCheckBox::toggled, body, &QWidget::setEnabled);
        connect(add, &QPushButton::clicked, this, [this] { editFeed(nullptr); });
        connect(change, &QPushButton::clicked, this, [this] { if (auto *item = list->currentItem()) editFeed(item); });
        connect(remove, &QPushButton::clicked, this, [this] { delete list->currentItem(); });
        connect(list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) { editFeed(item); });
        auto updateButtons = [this, add, change, remove] {
            add->setEnabled(list->topLevelItemCount() < MaxRssFeeds);
            change->setEnabled(list->currentItem() != nullptr);
            remove->setEnabled(list->currentItem() != nullptr);
        };
        connect(list, &QTreeWidget::currentItemChanged, this, updateButtons);
        connect(list->model(), &QAbstractItemModel::rowsInserted, this, updateButtons);
        connect(list->model(), &QAbstractItemModel::rowsRemoved, this, updateButtons);
        load(false, defaultRssFeeds());
        body->setEnabled(false);
        updateButtons();
    }
    bool enabled() const { return toggle->isChecked(); }
    QList<RssFeed> feeds() const {
        QList<RssFeed> result;
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            const auto *item = list->topLevelItem(i);
            result.append({item->text(0), item->text(1)});
        }
        return cleanRssFeeds(result);
    }
    void load(bool enabled, const QList<RssFeed> &feeds) {
        toggle->setChecked(enabled);
        list->clear();
        for (const auto &feed : cleanRssFeeds(feeds))
            new QTreeWidgetItem(list, {feed.name, feed.url});
        if (list->topLevelItemCount()) list->setCurrentItem(list->topLevelItem(0));
    }
private:
    Switch *toggle;
    QTreeWidget *list;
    void editFeed(QTreeWidgetItem *item) {
        if (!item && list->topLevelItemCount() >= MaxRssFeeds) return;
        QDialog dialog(this);
        dialog.setWindowTitle(ltr("RSS feed"));
        auto *form = new QFormLayout(&dialog);
        auto *name = new QLineEdit(item ? item->text(0) : QString());
        name->setMaxLength(64);
        auto *url = new QLineEdit(item ? item->text(1) : QString());
        url->setMaxLength(2048);
        url->setPlaceholderText("https://example.org/rss.xml");
        form->addRow(ltr("Name"), name);
        form->addRow(ltr("RSS URL"), url);
        auto *error = new QLabel;
        error->setWordWrap(true);
        form->addRow(error);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
            const auto clean = validRssUrl(url->text());
            if (clean.isEmpty()) { error->setText(ltr("Enter a valid HTTP or HTTPS RSS URL.")); return; }
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                auto *other = list->topLevelItem(i);
                if (other != item && other->text(1) == clean) {
                    error->setText(ltr("This RSS feed is already in the list.")); return;
                }
            }
            url->setText(clean);
            dialog.accept();
        });
        dialog.resize(420, dialog.sizeHint().height());
        if (dialog.exec() != QDialog::Accepted) return;
        if (!item) item = new QTreeWidgetItem(list);
        item->setText(0, name->text().simplified().isEmpty() ? QUrl(url->text()).host() : name->text().simplified());
        item->setText(1, url->text());
        list->setCurrentItem(item);
    }
};
} // namespace luvarek
