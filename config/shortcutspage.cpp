// SPDX-License-Identifier: GPL-3.0-or-later
#include "shortcutspage.hpp"
#include "../core/i18n.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace luvarek
{
namespace sc = shortcuts;
namespace
{
enum
{
    IdRole = Qt::UserRole + 1
};

// Waits for one key combination. It grabs the keyboard, so combinations the window
// manager has taken (Super+Left…) reach it too.
class KeyCapture : public QDialog
{
  public:
    QString key;
    std::function<QString(const QString &)> ownerOf; // who has it now, for the warning
    explicit KeyCapture(const QString &title, const QString &current, QWidget *parent)
        : QDialog(parent), key(current)
    {
        setWindowTitle(title);
        auto *box = new QVBoxLayout(this);
        auto *help = new QLabel(luvarek::ltr("Press the key combination; Super alone counts too. Esc cancels."));
        box->addWidget(help);
        shown = new QLabel;
        QFont f = shown->font();
        f.setPointSizeF(f.pointSizeF() * 1.6);
        f.setBold(true);
        shown->setFont(f);
        shown->setAlignment(Qt::AlignCenter);
        shown->setMinimumHeight(60);
        box->addWidget(shown);
        warning = new QLabel;
        warning->setWordWrap(true);
        box->addWidget(warning);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)
            ->setText(luvarek::ltr("OK")); // no Qt translator is loaded
        buttons->button(QDialogButtonBox::Cancel)->setText(luvarek::ltr("Cancel"));
        auto *none = buttons->addButton(luvarek::ltr("None"), QDialogButtonBox::ResetRole);
        for (auto *b : buttons->buttons())
            b->setFocusPolicy(Qt::NoFocus); // every key goes to the capture
        box->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(none, &QPushButton::clicked, this,
                [this]
                {
                    key.clear();
                    accept();
                });
        update(current);
        setMinimumWidth(420);
    }

  protected:
    void showEvent(QShowEvent *e) override
    {
        QDialog::showEvent(e);
        grabKeyboard();
    }
    void hideEvent(QHideEvent *e) override
    {
        releaseKeyboard();
        QDialog::hideEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape && e->modifiers() == Qt::NoModifier)
        {
            reject();
            return;
        }
        const QString k = sc::fromQt(e->key(), int(e->modifiers()), e->text());
        if (k.isEmpty())
        {
            // A modifier alone: wait for the rest. dev30: Super released alone is a tap.
            tapPending = !sc::fromQtTap(e->key()).isEmpty() && !e->isAutoRepeat();
            return;
        }
        tapPending = false;
        key = k;
        update(k);
    }
    void keyReleaseEvent(QKeyEvent *e) override
    {
        if (tapPending && !e->isAutoRepeat() && !sc::fromQtTap(e->key()).isEmpty())
        {
            key = sc::fromQtTap(e->key());
            update(key);
        }
        tapPending = false;
    }

  private:
    QLabel *shown, *warning;
    bool tapPending = false;
    void update(const QString &k)
    {
        shown->setText(k.isEmpty() ? luvarek::ltr("(none)") : k);
        const QString owner = ownerOf && !k.isEmpty() ? ownerOf(k) : QString();
        warning->setText(owner.isEmpty() ? QString()
                                         : luvarek::ltr("Already used by “%1”: accepting takes it from there.")
                                               .arg(owner));
    }
};
} // namespace

ShortcutsPage::ShortcutsPage(QWidget *parent) : ExtraPage(parent)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    auto *intro = new QLabel(
        luvarek::ltr("Double-click a shortcut to change it. Changes work as soon as you press Apply, "
          "without logging out."));
    intro->setWordWrap(true);
    intro->setObjectName("note");
    box->addWidget(intro);
    tree = new QTreeWidget;
    tree->setColumnCount(3);
    tree->setHeaderLabels(
        {luvarek::ltr("Action"), luvarek::ltr("Shortcut"), luvarek::ltr("Alternative")});
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree->setMinimumHeight(380);
    box->addWidget(tree, 1);
    conflictNote = new QLabel;
    conflictNote->setWordWrap(true);
    box->addWidget(conflictNote);
    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(luvarek::ltr("Add a command shortcut…"));
    removeButton = new QPushButton(luvarek::ltr("Remove"));
    auto *defaults = new QPushButton(luvarek::ltr("Restore the defaults"));
    buttons->addWidget(add);
    buttons->addWidget(removeButton);
    buttons->addStretch();
    buttons->addWidget(defaults);
    box->addLayout(buttons);
    auto *fixed = new QLabel(
        luvarek::ltr("Fixed: volume, brightness and media keys (panel) · Super+drag moves or resizes a "
          "window · double click on a title maximizes."));
    fixed->setWordWrap(true);
    fixed->setObjectName("note");
    box->addWidget(fixed);

    connect(tree, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *i, int c) { edit(i, c); });
    connect(tree, &QTreeWidget::currentItemChanged, this,
            [this]
            {
                auto *i = tree->currentItem();
                removeButton->setEnabled(i && i->data(0, IdRole).toString().startsWith("custom:"));
            });
    connect(add, &QPushButton::clicked, this, [this] { addCustom(); });
    connect(removeButton, &QPushButton::clicked, this,
            [this]
            {
                auto *i = tree->currentItem();
                if (!i)
                    return;
                const QString id = i->data(0, IdRole).toString();
                if (!id.startsWith("custom:"))
                    return;
                config.custom.removeAt(id.mid(7).toInt());
                fill();
            });
    connect(defaults, &QPushButton::clicked, this,
            [this]
            {
                if (QMessageBox::question(
                        this, luvarek::ltr("Shortcuts"),
                        luvarek::ltr("Restore the default shortcuts? Your command shortcuts stay.")) !=
                    QMessageBox::Yes)
                    return;
                config.keys.clear();
                // A command shortcut that now collides with a default loses that key.
                for (auto &c : config.custom)
                    for (const auto &a : sc::actions())
                        for (const auto &k : sc::keysFor(config, a.id))
                            c.keys.removeAll(k);
                fill();
            });
}

void ShortcutsPage::load()
{
    config = sc::load();
    fill();
}

bool ShortcutsPage::save(QString *error)
{
    return sc::save(config, error);
}

QString ShortcutsPage::nameOf(const QString &owner) const
{
    if (owner.startsWith("custom:"))
    {
        const int i = owner.mid(7).toInt();
        return i >= 0 && i < config.custom.size() ? config.custom[i].name : owner;
    }
    for (const auto &a : sc::actions())
        if (a.id == owner)
            return sc::label(a);
    return owner;
}

QStringList ShortcutsPage::keysOf(const QString &id) const
{
    if (id.startsWith("custom:"))
    {
        const int i = id.mid(7).toInt();
        return i >= 0 && i < config.custom.size() ? config.custom[i].keys : QStringList();
    }
    return sc::keysFor(config, id);
}

void ShortcutsPage::setKeys(const QString &id, const QStringList &keys)
{
    QStringList clean;
    for (const auto &k : keys)
        if (!k.isEmpty() && !clean.contains(k))
            clean << k;
    if (id.startsWith("custom:"))
    {
        const int i = id.mid(7).toInt();
        if (i >= 0 && i < config.custom.size())
            config.custom[i].keys = clean;
        return;
    }
    // Only what differs from the defaults is written.
    QStringList defaults;
    for (const auto &a : sc::actions())
        if (a.id == id)
            for (const auto &k : a.defaults)
                defaults << sc::normalized(k);
    if (clean == defaults)
        config.keys.remove(id);
    else
        config.keys.insert(id, clean);
}

void ShortcutsPage::take(const QString &key, const QString &keep)
{
    for (const auto &a : sc::actions())
        if (a.id != keep && a.editable && sc::keysFor(config, a.id).contains(key))
        {
            auto keys = sc::keysFor(config, a.id);
            keys.removeAll(key);
            setKeys(a.id, keys);
        }
    for (int i = 0; i < config.custom.size(); ++i)
        if (QStringLiteral("custom:%1").arg(i) != keep)
            config.custom[i].keys.removeAll(key);
}

void ShortcutsPage::fill()
{
    const QString keep =
        tree->currentItem() ? tree->currentItem()->data(0, IdRole).toString() : QString();
    tree->clear();
    auto add = [&](const QString &id, const QString &name, const QStringList &keys, bool editable)
    {
        auto *i = new QTreeWidgetItem(tree, {name, keys.value(0), keys.value(1)});
        i->setData(0, IdRole, id);
        if (!editable)
        {
            i->setDisabled(true);
            i->setToolTip(0, luvarek::ltr("Fixed: the window switcher ends when Alt is released."));
        }
        if (id == keep)
            tree->setCurrentItem(i);
    };
    for (const auto &a : sc::actions())
        add(a.id, sc::label(a), a.editable ? sc::keysFor(config, a.id) : a.defaults, a.editable);
    for (int i = 0; i < config.custom.size(); ++i)
        add(QStringLiteral("custom:%1").arg(i),
            config.custom[i].name + "  —  " + config.custom[i].command, config.custom[i].keys,
            true);
    QStringList lines;
    for (const auto &c : sc::conflicts(config))
    {
        auto parts = c.split('\t');
        const QString key = parts.takeFirst();
        QStringList names;
        for (const auto &p : parts)
            names << nameOf(p);
        lines << luvarek::ltr("%1 is used by %2").arg(key, names.join(luvarek::ltr(" and ")));
    }
    conflictNote->setText(lines.isEmpty() ? QString()
                                          : luvarek::ltr("Conflicts: ") + lines.join("; "));
    removeButton->setEnabled(tree->currentItem() &&
                             tree->currentItem()->data(0, IdRole).toString().startsWith("custom:"));
}

void ShortcutsPage::edit(QTreeWidgetItem *item, int column)
{
    if (!item || item->isDisabled())
        return;
    const QString id = item->data(0, IdRole).toString();
    const int slot = column == 2 ? 1 : 0;
    auto keys = keysOf(id);
    KeyCapture dialog(item->text(0), keys.value(slot), this);
    dialog.ownerOf = [this, id](const QString &k)
    {
        const QString o = sc::owner(config, k, id);
        return o.isEmpty() ? QString() : nameOf(o);
    };
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (!dialog.key.isEmpty())
        take(dialog.key, id);
    keys = keysOf(id);
    while (keys.size() <= slot)
        keys << QString();
    keys[slot] = dialog.key;
    setKeys(id, keys);
    fill();
}

void ShortcutsPage::addCustom()
{
    QDialog d(this);
    d.setWindowTitle(luvarek::ltr("Command shortcut"));
    auto *form = new QFormLayout(&d);
    auto *name = new QLineEdit;
    auto *command = new QLineEdit;
    command->setPlaceholderText("rox-filer2-qt ~/Descargas");
    auto *keyButton = new QPushButton(luvarek::ltr("Choose…"));
    QString key;
    form->addRow(luvarek::ltr("Name"), name);
    form->addRow(luvarek::ltr("Command"), command);
    form->addRow(luvarek::ltr("Shortcut"), keyButton);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)
        ->setText(luvarek::ltr("OK")); // no Qt translator is loaded
    buttons->button(QDialogButtonBox::Cancel)->setText(luvarek::ltr("Cancel"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(keyButton, &QPushButton::clicked, &d,
            [&]
            {
                KeyCapture c(luvarek::ltr("Shortcut"), key, &d);
                c.ownerOf = [this](const QString &k)
                {
                    const QString o = sc::owner(config, k);
                    return o.isEmpty() ? QString() : nameOf(o);
                };
                if (c.exec() == QDialog::Accepted)
                {
                    key = c.key;
                    keyButton->setText(key.isEmpty() ? luvarek::ltr("Choose…") : key);
                }
            });
    if (d.exec() != QDialog::Accepted || command->text().trimmed().isEmpty())
        return;
    if (!key.isEmpty())
        take(key, QString());
    config.custom << sc::Custom{
        name->text().trimmed().isEmpty() ? command->text().trimmed() : name->text().trimmed(),
        command->text().trimmed(), key.isEmpty() ? QStringList() : QStringList{key}};
    fill();
}
} // namespace luvarek
