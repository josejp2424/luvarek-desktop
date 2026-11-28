// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: clipboard history in the tray. Click (or Super+V) opens the list; a click on an
// entry puts it back on the clipboard.
#pragma once
#include "cliphistory.hpp"
#include <QToolButton>
#include <functional>

class QLineEdit;
class QListWidget;
class QTimer;

namespace luvarek
{
class AppletPopup;
class ClipboardApplet : public QToolButton
{
  public:
    explicit ClipboardApplet(QWidget *parent = nullptr);
    ~ClipboardApplet() override;
    std::function<bool()> panelOnTop;
    void setOptions(bool enabled, int size, bool remember);
    void openPopup();
    // dev36: forgets the whole history, pinned entries too, in memory and on disk
    // (Config → Panel → System tray → Clear saved history).
    void forget();
    const ClipHistory &history() const
    {
        return list;
    }
    static QString storePath(); // ~/.local/share/luvarek/clipboard.json

  protected:
    void changeEvent(QEvent *) override;

  private:
    void changed();
    void refill();
    void use(int index);
    void saveSoon();
    ClipHistory list;
    bool enabled = true, remember = true, ownChange = false;
    AppletPopup *popup;
    QLineEdit *search;
    QListWidget *rows;
    QTimer *saveTimer;
};
} // namespace luvarek
