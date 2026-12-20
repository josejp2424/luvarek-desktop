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
    // 0.1.6-dev22: true once, after save() applied the chosen theme; *message is the
    // status line to show.
    bool takeApplied(QString *message);

  private:
    void refreshDetails();
    void apply();
    // Applies the selected theme with the chosen options; false and *message on error.
    bool applySelected(QString *message);
    void install();
    void create();
    void exportTheme();
    void remove();
    QString selectedId() const;
    QListWidget *list;
    QLabel *details;
    QCheckBox *colors, *windows, *menu, *icons, *notifications, *panel, *wallpaper;
    QPushButton *applyButton, *exportButton, *removeButton;
    // 0.1.6-dev22: the user picked a theme (or changed its options) and has not applied it
    // yet; Config's Apply and OK apply it then.
    bool pending = false, loading = false, appliedBySave = false;
    QString appliedMessage;
};
} // namespace luvarek
