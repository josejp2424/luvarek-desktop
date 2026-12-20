// SPDX-License-Identifier: GPL-3.0-or-later
#include "globalthemespage.hpp"
#include "../core/i18n.hpp"
#include "globaltheme.hpp"
#include "switch.hpp"
#include "themepreview.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QTextEdit>
#include <QVBoxLayout>
#include <pwd.h>
#include <unistd.h>

namespace luvarek
{
namespace
{
QString realName()
{
    if (const passwd *pw = getpwuid(getuid()))
    {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0).trimmed();
        return gecos.isEmpty() ? QString::fromLocal8Bit(pw->pw_name) : gecos;
    }
    return qEnvironmentVariable("USER");
}
QPixmap thumbnail(const GlobalTheme &theme, const QSize &size)
{
    QImage image(theme.preview());
    if (image.isNull())
    {
        // No preview.png (hand-made or imported): draw it, it is the real preview.
        PreviewState s;
        s.theme = "external:global-" + theme.id;
        s.colors = theme.colors;
        s.icons = theme.icons;
        s.gtk = theme.gtkName();
        s.title = theme.decoration.value("title_height").toInt(36);
        s.border = theme.decoration.value("border").toInt(2);
        s.buttonsLeft = theme.decoration.value("buttons").toString() == "left";
        s.decoration = theme.decoration.value("style").toString();
        ThemePreview preview;
        preview.resize(ThemePreview::Width, ThemePreview::Height);
        preview.setState(s);
        image = preview.image();
    }
    return QPixmap::fromImage(image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
} // namespace

GlobalThemesPage::GlobalThemesPage(QWidget *parent) : ExtraPage(parent)
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    auto *intro = new QLabel(
        luvarek::ltr("A global theme changes everything at once: colours (Qt and a matching GTK3 theme), "
          "window frames, menu, icons, cursor and notifications. Themes made with Luvarek are "
          "GPL-3 and can be shared as .luvarek-theme files."));
    intro->setWordWrap(true);
    intro->setObjectName("note");
    box->addWidget(intro);
    list = new QListWidget;
    list->setViewMode(QListView::IconMode);
    list->setIconSize(QSize(240, 136));
    list->setGridSize(QSize(262, 178));
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setWordWrap(true);
    list->setMinimumHeight(380);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    box->addWidget(list, 1);
    details = new QLabel;
    details->setWordWrap(true);
    details->setTextFormat(Qt::PlainText);
    box->addWidget(details);
    // dev36: three per row (in one row the page scrolled sideways in longer languages).
    auto *options = new QGridLayout;
    options->setHorizontalSpacing(14);
    colors = new QCheckBox(luvarek::ltr("Colours and GTK"));
    windows = new QCheckBox(luvarek::ltr("Window frames"));
    menu = new QCheckBox(luvarek::ltr("Menu"));
    icons = new QCheckBox(luvarek::ltr("Icons and cursor"));
    notifications = new QCheckBox(luvarek::ltr("Notifications"));
    wallpaper = new QCheckBox(luvarek::ltr("Apply theme wallpaper"));
    wallpaper->setChecked(true);
    panel = new QCheckBox(luvarek::ltr("Panel layout"));
    for (auto *c : {colors, windows, menu, icons, notifications})
        c->setChecked(true);
    panel->setToolTip(luvarek::ltr("Panel style, position, height and icon sizes, if provided by the theme."));
    int at = 0;
    for (auto *c : {colors, windows, menu, icons, notifications, panel, wallpaper})
        options->addWidget(c, at / 3, at % 3), ++at;
    options->setColumnStretch(3, 1);
    box->addLayout(options);
    auto *buttons = new QHBoxLayout;
    applyButton = new QPushButton(luvarek::ltr("Apply"));
    applyButton->setDefault(true);
    auto *installButton = new QPushButton(luvarek::ltr("Install from file…"));
    auto *createButton =
        new QPushButton(luvarek::ltr("Create from my desktop…"));
    exportButton = new QPushButton(luvarek::ltr("Export…"));
    removeButton = new QPushButton(luvarek::ltr("Remove","delete files"));
    for (auto *b :
         {applyButton, installButton, createButton, exportButton, removeButton})
        buttons->addWidget(b);
    buttons->addStretch();
    box->addLayout(buttons);

    connect(list, &QListWidget::currentItemChanged, this, [this]
            {
                refreshDetails();
                if (!loading)
                    pending = list->currentItem() != nullptr;
            });
    for (auto *c : {colors, windows, menu, icons, notifications, panel, wallpaper})
        connect(c, &QCheckBox::toggled, this, [this] { if (!loading && list->currentItem()) pending = true; });
    connect(list, &QListWidget::itemDoubleClicked, this, [this] { apply(); });
    connect(applyButton, &QPushButton::clicked, this, &GlobalThemesPage::apply);
    connect(installButton, &QPushButton::clicked, this, &GlobalThemesPage::install);
    connect(createButton, &QPushButton::clicked, this, &GlobalThemesPage::create);
    connect(exportButton, &QPushButton::clicked, this, &GlobalThemesPage::exportTheme);
    connect(removeButton, &QPushButton::clicked, this, &GlobalThemesPage::remove);
    // Config calls load() with the other pages.
}

QString GlobalThemesPage::selectedId() const
{
    auto *item = list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void GlobalThemesPage::load()
{
    loading = true;
    const QString keep = selectedId(), current = currentGlobalThemeId();
    list->clear();
    for (const auto &theme : globalThemes())
    {
        auto *item = new QListWidgetItem(QIcon(thumbnail(theme, list->iconSize())),
                                         (theme.id == current ? "✓ " : "") + theme.displayName(), list);
        item->setData(Qt::UserRole, theme.id);
        item->setToolTip(theme.displayDescription());
        if (theme.id == (keep.isEmpty() ? current : keep))
            list->setCurrentItem(item);
    }
    if (!list->currentItem() && list->count())
        list->setCurrentRow(0);
    if (!list->count())
        details->setText(
            luvarek::ltr("No global themes installed yet. Create one from your desktop, install a "
              ".luvarek-theme "
              "file, or install the luvarek-extra-themes package."));
    refreshDetails();
    // A selection kept across a reload is only pending if it is not the theme in use.
    pending = pending && selectedId() != current;
    loading = false;
}

// 0.1.6-dev22: Config's Apply and OK call this. In dev21 it did nothing ("themes are
// applied with their own button"), so a theme chosen in the list was only applied by the
// Apply button of this page.
bool GlobalThemesPage::save(QString *error)
{
    if (!pending || !findGlobalTheme(selectedId()))
        return true;
    QString message;
    if (!applySelected(&message))
    {
        if (error)
            *error = message;
        return false;
    }
    appliedBySave = true;
    appliedMessage = message;
    return true;
}

bool GlobalThemesPage::takeApplied(QString *message)
{
    if (!appliedBySave)
        return false;
    appliedBySave = false;
    if (message)
        *message = appliedMessage;
    return true;
}

void GlobalThemesPage::refreshDetails()
{
    const auto theme = findGlobalTheme(selectedId());
    applyButton->setEnabled(theme.has_value());
    exportButton->setEnabled(theme.has_value());
    removeButton->setEnabled(theme && !theme->system);
    wallpaper->setEnabled(theme && !theme->wallpaper().isEmpty());
    if (!theme)
        return;
    QStringList lines;
    lines << QStringLiteral("%1 %2 — %3")
                 .arg(theme->displayName(), theme->version,
                      theme->author.isEmpty() ? luvarek::ltr("unknown author")
                                              : theme->author);
    QString license = luvarek::ltr("Licence: ") + theme->license;
    if (!theme->gpl3())
        license += luvarek::ltr("  (not GPL-3: it cannot go to the Luvarek catalog)");
    lines << license;
    if (!theme->basedOn.isEmpty())
        lines << luvarek::ltr("Based on: ") + theme->basedOn.value("name").toString() +
                     (theme->basedOn.value("author").toString().isEmpty()
                          ? QString()
                          : " — " + theme->basedOn.value("author").toString());
    if (!theme->displayDescription().isEmpty())
        lines << theme->displayDescription();
    QStringList parts;
    if (!theme->icons.isEmpty())
        parts << luvarek::ltr("icons ") + theme->icons;
    if (!theme->decoration.isEmpty())
        parts << (theme->decoration.value("buttons").toString() == "left"
                      ? luvarek::ltr("buttons on the left")
                      : luvarek::ltr("buttons on the right"));
    if (!theme->menu.isEmpty())
        parts << luvarek::ltr("menu design");
    if (!theme->panel.isEmpty())
        parts << luvarek::ltr("panel layout");
    if (!parts.isEmpty())
        lines << luvarek::ltr("Includes: ") + parts.join(", ");
    lines << (theme->system ? luvarek::ltr("Installed by a package")
                            : luvarek::ltr("Yours: ") + theme->dir);
    details->setText(lines.join('\n'));
    panel->setEnabled(!theme->panel.isEmpty());
    menu->setEnabled(!theme->menu.isEmpty());
}

void GlobalThemesPage::apply()
{
    QString message;
    if (!applySelected(&message))
    {
        if (!message.isEmpty())
            QMessageBox::warning(this, luvarek::ltr("Global themes"), message);
        return;
    }
    if (reloadAll)
        reloadAll();
    if (showStatus)
        showStatus(message);
}

bool GlobalThemesPage::applySelected(QString *message)
{
    const auto theme = findGlobalTheme(selectedId());
    if (!theme)
        return false;
    ApplyOptions o;
    o.colors = colors->isChecked();
    o.windows = windows->isChecked();
    o.menu = menu->isChecked() && menu->isEnabled();
    o.icons = icons->isChecked();
    o.notifications = notifications->isChecked();
    o.wallpaper = wallpaper->isChecked() && wallpaper->isEnabled();
    o.panel = panel->isChecked() && panel->isEnabled();
    QString error;
    if (!applyGlobalTheme(*theme, o, &error))
    {
        *message = error;
        return false;
    }
    pending = false;
    *message =
            QStandardPaths::findExecutable("xsettingsd").isEmpty()
                ? luvarek::ltr("%1 applied. Luvarek and Qt programs change now; GTK programs when restarted "
                    "(install xsettingsd to change them at once too).")
                      .arg(theme->displayName())
                : luvarek::ltr("%1 applied.").arg(theme->displayName());
    return true;
}

void GlobalThemesPage::install()
{
    const QString file = QFileDialog::getOpenFileName(
        this, luvarek::ltr("Install a global theme"), QDir::homePath(),
        luvarek::ltr("Luvarek themes (*.luvarek-theme *.tar.gz)"));
    if (file.isEmpty())
        return;
    QString error, id;
    if (!installGlobalTheme(file, &error, &id))
    {
        QMessageBox::warning(this, luvarek::ltr("Global themes"), error);
        return;
    }
    load();
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->data(Qt::UserRole).toString() == id)
            list->setCurrentRow(i);
    if (showStatus)
        showStatus(luvarek::ltr("Theme installed."));
}

void GlobalThemesPage::create()
{
    QDialog dialog(this);
    dialog.setWindowTitle(luvarek::ltr("Create a global theme"));
    auto *form = new QFormLayout(&dialog);
    auto *name = new QLineEdit;
    auto *author = new QLineEdit(realName());
    auto *description = new QTextEdit;
    description->setMaximumHeight(80);
    auto *withPanel =
        new QCheckBox(luvarek::ltr("Include the panel layout"));
    // The licence is not a choice: themes made with Luvarek are GPL-3.
    const auto preview = globalThemeFromCurrent("x", {}, {}, false);
    auto *license = new QLabel(
        QString::fromLatin1(preview.license == "GPL-3.0-only" ? "GPL-3.0-only"
                                                              : kCreatedThemeLicense) +
        "\n" +
        (preview.license == "GPL-3.0-only"
             ? luvarek::ltr("(the current colours come from a GPL-3.0-only theme, so this one is too)")
             : luvarek::ltr("Themes made with Luvarek are always GPL-3.")));
    license->setWordWrap(true);
    form->addRow(luvarek::ltr("Name"), name);
    form->addRow(luvarek::ltr("Author"), author);
    form->addRow(luvarek::ltr("Description"), description);
    form->addRow(QString(), withPanel);
    form->addRow(luvarek::ltr("Licence"), license);
    auto *note = new QLabel(
        luvarek::ltr("It contains your colours, window frame, menu design, icon and cursor names and "
          "notification theme — not the icons themselves, nor your wallpaper."));
    note->setWordWrap(true);
    form->addRow(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || name->text().trimmed().isEmpty())
        return;
    auto theme = globalThemeFromCurrent(name->text(), author->text(), description->toPlainText(),
                                        withPanel->isChecked());
    if (findGlobalTheme(theme.id) &&
        QMessageBox::question(this, luvarek::ltr("Global themes"),
                              luvarek::ltr("A theme called %1 exists. Replace your copy?")
                                  .arg(theme.id)) != QMessageBox::Yes)
        return;
    const QString dir = userGlobalThemeDir() + "/" + theme.id;
    QDir(dir).removeRecursively();
    QString error;
    if (!saveGlobalTheme(theme, dir, &error))
    {
        QMessageBox::warning(this, luvarek::ltr("Global themes"), error);
        return;
    }
    theme.dir = dir;
    thumbnail(theme, QSize(ThemePreview::Width, ThemePreview::Height))
        .save(dir + "/preview.png", "PNG");
    load();
    if (showStatus)
        showStatus(luvarek::ltr("Theme created. Use Export… to share it."));
}

void GlobalThemesPage::exportTheme()
{
    const auto theme = findGlobalTheme(selectedId());
    if (!theme)
        return;
    const QString file = QFileDialog::getSaveFileName(
        this, luvarek::ltr("Export the theme"),
        QDir::homePath() + "/" + theme->id + ".luvarek-theme",
        luvarek::ltr("Luvarek themes (*.luvarek-theme)"));
    if (file.isEmpty())
        return;
    QString error;
    if (!exportGlobalTheme(*theme, file, &error))
        QMessageBox::warning(this, luvarek::ltr("Global themes"), error);
    else if (showStatus)
        showStatus(luvarek::ltr("Exported to %1").arg(file));
}

void GlobalThemesPage::remove()
{
    const auto theme = findGlobalTheme(selectedId());
    if (!theme || theme->system)
        return;
    if (QMessageBox::question(this, luvarek::ltr("Global themes"),
                              luvarek::ltr("Remove %1?").arg(theme->displayName())) !=
        QMessageBox::Yes)
        return;
    QString error;
    if (!removeGlobalTheme(theme->id, &error))
        QMessageBox::warning(this, luvarek::ltr("Global themes"), error);
    load();
}
} // namespace luvarek
