// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: Config → Shortcuts, editable.
#pragma once
#include "extrapages.hpp"
#include "shortcuts.hpp"

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace luvarek
{
class ShortcutsPage : public ExtraPage
{
  public:
    explicit ShortcutsPage(QWidget *parent = nullptr);
    void load() override;
    bool save(QString *error) override;

  private:
    void fill();
    void edit(QTreeWidgetItem *item, int column);
    void addCustom();
    QString nameOf(const QString &owner) const;
    // Removes `key` from whoever has it (except `keep`), so a shortcut has one owner.
    void take(const QString &key, const QString &keep);
    void setKeys(const QString &id, const QStringList &keys);
    QStringList keysOf(const QString &id) const;
    shortcuts::Config config;
    QTreeWidget *tree;
    QLabel *conflictNote;
    QPushButton *removeButton;
};
} // namespace luvarek
