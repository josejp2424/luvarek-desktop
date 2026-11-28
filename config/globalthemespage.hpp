// SPDX-License-Identifier: GPL-3.0-or-later
// dev27: Config → Global themes.
#pragma once
#include "extrapages.hpp"
#include <functional>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace luvarek
{
class GlobalThemesPage : public ExtraPage
{
  public:
    explicit GlobalThemesPage(QWidget *parent = nullptr);
    void load() override;
    bool save(QString *error) override;
    std::function<void()> reloadAll;                 // the rest of Config re-reads the files
    std::function<void(const QString &)> showStatus; // Config's status line

  private:
    void refreshDetails();
    void apply();
    void install();
    void create();
    void exportTheme();
    void remove();
    QString selectedId() const;
    QListWidget *list;
    QLabel *details;
    QCheckBox *colors, *windows, *menu, *icons, *notifications, *panel;
    QPushButton *applyButton, *exportButton, *removeButton;
};
} // namespace luvarek
