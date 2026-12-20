// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../core/dockappearance.hpp"
#include "../core/i18n.hpp"
#include <QWidget>
#include <QFormLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QLabel>
namespace luvarek {
class DockAppearanceEditor final : public QWidget {
    std::array<DockAppearance,4> values;
    int current=0;
    QComboBox *module,*preset,*color;
    QCheckBox *background,*frame,*magnify,*frost;
    QSpinBox *backgroundOpacity,*frameOpacity,*radius,*spacing;
    bool loading=false;
    void store(){if(loading)return;auto &a=values[current];a.background=background->isChecked();a.frame=frame->isChecked();a.magnify=magnify->isChecked();a.frost=frost->isChecked();a.backgroundOpacity=backgroundOpacity->value();a.frameOpacity=frameOpacity->value();a.radius=radius->value();a.spacing=spacing->value();a.frameColor=color->currentData().toString();}
    void syncPreset(){const bool before=loading;loading=true;preset->setCurrentIndex(background->isChecked()?(frame->isChecked()?0:1):(frame->isChecked()?3:2));backgroundOpacity->setEnabled(background->isChecked());frameOpacity->setEnabled(frame->isChecked());color->setEnabled(frame->isChecked());loading=before;}
    void load(){loading=true;const auto &a=values[current];background->setChecked(a.background);frame->setChecked(a.frame);magnify->setChecked(a.magnify);frost->setChecked(a.frost);backgroundOpacity->setValue(a.backgroundOpacity);frameOpacity->setValue(a.frameOpacity);radius->setValue(a.radius);spacing->setValue(a.spacing);color->setCurrentIndex(color->findData(a.frameColor));magnify->setEnabled(current==1||current==2);syncPreset();loading=false;}
public:
    DockAppearanceEditor(const std::array<DockAppearance,4> &initial,QWidget *parent=nullptr):QWidget(parent),values(initial){
        auto *f=new QFormLayout(this);f->setContentsMargins(0,0,0,0);
        module=new QComboBox(this);module->addItems({ltr("System"),ltr("Categories"),ltr("Open applications module"),ltr("System tray")});f->addRow(ltr("Module"),module);
        preset=new QComboBox(this);preset->addItems({ltr("Background and frame"),ltr("Background only"),ltr("Fully transparent"),ltr("Frame only")});f->addRow(ltr("Appearance"),preset);
        auto check=[&](const QString &label){auto *w=new QCheckBox(label,this);f->addRow(w);return w;};
        auto spin=[&](const QString &label,int high,const QString &suffix){auto *w=new QSpinBox(this);w->setRange(0,high);w->setSuffix(suffix);f->addRow(label,w);return w;};
        background=check(ltr("Show background"));backgroundOpacity=spin(ltr("Background opacity"),100," %");
        frame=check(ltr("Show frame"));frameOpacity=spin(ltr("Frame opacity"),100," %");
        color=new QComboBox(this);color->addItem(ltr("Theme foreground"),"theme");color->addItem(ltr("Theme accent"),"accent");f->addRow(ltr("Frame color"),color);
        radius=spin(ltr("Corner radius"),40," px");spacing=spin(ltr("Icon spacing"),24," px");
        magnify=check(ltr("Icon magnification"));frost=check(ltr("Luvarek Frost"));
        connect(module,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int i){store();current=i;load();});
        connect(preset,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int i){if(loading)return;loading=true;background->setChecked(i==0||i==1);frame->setChecked(i==0||i==3);loading=false;syncPreset();});
        for(auto *w:{background,frame})connect(w,&QCheckBox::toggled,this,[this]{if(!loading)syncPreset();});
        load();
    }
    std::array<DockAppearance,4> result(){store();return values;}
};
}
