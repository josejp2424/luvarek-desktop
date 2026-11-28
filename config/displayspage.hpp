// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: Config → Screens.
#pragma once
#include "display.hpp"
#include "extrapages.hpp"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QTimeEdit;

namespace luvarek
{
class ArrangementView;
class DisplaysPage : public ExtraPage
{
  public:
    explicit DisplaysPage(QWidget *parent = nullptr);
    void load() override;
    bool save(QString *error) override;
    // Seconds to keep a new setup before going back, unless confirmed (tests use less).
    int confirmSeconds = 15;

  private:
    void select(int index);
    void fillModes();
    // dev28-fix1
    void fillMirrorChoices();
    void setMirror(int index, const QString &target);
    void relayout(); // scales from sizes, positions from 0,0, redraw
    void identify();
    // Asks to keep the new setup; false when the time runs out or the person says no.
    bool confirmKeep();
    display::Layout layout, original;
    int selected = -1;
    bool filling = false;
    ArrangementView *view;
    QComboBox *screen, *resolution, *refresh, *rotation, *scale, *policy;
    QComboBox *mirror, *reflect, *size;
    QPushButton *autoButton, *mirrorAll, *extendAll;
    QCheckBox *enabled, *primary;
    QLabel *note;
    QPushButton *identifyButton;
        int savedScale = 100;
    QString savedPolicy;
    // dev29: night light
    QCheckBox *night;
    QComboBox *nightMode;
    QSlider *nightTemp;
    QLabel *nightValue;
    QTimeEdit *nightFrom, *nightTo;
    QPushButton *nightTry;
};
} // namespace luvarek
