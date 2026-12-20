// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../core/panelsettings.hpp"
#include "../core/core.hpp"
#include <QProcess>
#include <QFileDialog>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>
#include "windowfit.hpp"
#include "dockappearanceeditor.hpp"
#include <QGroupBox>
#include <initializer_list>
#include <QScrollArea>
#include <QScreen>
#include <QVBoxLayout>
#include <QScrollBar>
#include <QGuiApplication>
#include <QFile>
#include <algorithm>
namespace luvarek {
inline void configureDock(QWidget *parent) {
    QSettings s(configDir()+"/panel.conf",QSettings::IniFormat);
    s.sync();
    const auto d=DockSettings::read(s);
    QDialog dialog(parent);dialog.setWindowTitle("Luvarek Dock - Panel");
    // 0.1.6-dev8: the options scroll and OK/Cancel stay visible; the dialog was taller
    // than a 720/768 px screen, which hid "Preview Genesis" and the buttons.
    auto *outer=new QVBoxLayout(&dialog);
    auto *scroll=new QScrollArea(&dialog);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page=new QWidget(scroll);auto *form=new QFormLayout(page);scroll->setWidget(page);outer->addWidget(scroll);
    auto *mode=new QComboBox(&dialog);
    mode->addItem(ltr("Panel only"),"panel");mode->addItem(ltr("Dock only"),"dock");mode->addItem(ltr("Panel and dock"),"both");
    mode->setCurrentIndex(mode->findData(d.mode));form->addRow(ltr("Desktop mode"),mode);
    auto *presentation=new QComboBox(&dialog);
    presentation->addItem(ltr("Complete Dock"),"complete");presentation->addItem(ltr("Modular Dock"),"modular");
    presentation->addItem(ltr("Free layout"),"free");
    presentation->setCurrentIndex(presentation->findData(d.presentation));form->addRow(ltr("Dock presentation"),presentation);
    auto *edge=new QComboBox(&dialog);
    edge->addItem(ltr("Default"),"default");edge->addItem(ltr("Top"),"top");edge->addItem(ltr("Bottom"),"bottom");edge->addItem(ltr("Left"),"left");edge->addItem(ltr("Right"),"right");
    edge->setCurrentIndex(edge->findData(d.modularEdge));form->addRow(ltr("Position"),edge);
    auto updateEdge=[=]{edge->setEnabled(mode->currentData().toString()=="dock"&&presentation->currentData().toString()=="modular");};
    QObject::connect(mode,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){updateEdge();});
    QObject::connect(presentation,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){updateEdge();});updateEdge();
    auto *locked=new QCheckBox(ltr("Lock dock"),&dialog);locked->setChecked(d.locked);form->addRow(locked);
    auto *hint=new QLabel(ltr("Unlocked, the modules move from any point and resize from their edges and corners. Right-click a module for more options."),&dialog);hint->setWordWrap(true);form->addRow(hint);
    // 0.1.6-dev16
    auto *restoreLayout=new QPushButton(ltr("Restore default layout"),&dialog);form->addRow(restoreLayout);
    QObject::connect(restoreLayout,&QPushButton::clicked,&dialog,[]{
        for(const char *name:{"modular","free"})QFile::remove(configDir()+"/dock-layout/"+name+".conf");
        QProcess::startDetached(sibling("luvarek-panel"),{"--reload"});
    });
    auto *tasksWhenEmpty=new QComboBox(&dialog);tasksWhenEmpty->addItem(ltr("Always visible"),"show");tasksWhenEmpty->addItem(ltr("Hide when empty"),"hide");
    tasksWhenEmpty->setCurrentIndex(tasksWhenEmpty->findData(d.tasksWhenEmpty));form->addRow(ltr("Open applications module"),tasksWhenEmpty);
    auto *popupClose=new QComboBox(&dialog);popupClose->addItem(ltr("Only by click or Escape"),"click");popupClose->addItem(ltr("Automatically when the pointer leaves"),"auto");
    popupClose->setCurrentIndex(popupClose->findData(d.popupClose));form->addRow(ltr("Close category popups"),popupClose);
    auto *popupDelay=new QSpinBox(&dialog);popupDelay->setRange(150,3000);popupDelay->setSingleStep(50);popupDelay->setSuffix(" ms");popupDelay->setValue(d.popupDelay);form->addRow(ltr("Close delay"),popupDelay);
    popupDelay->setEnabled(d.popupClose=="auto");
    QObject::connect(popupClose,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){popupDelay->setEnabled(popupClose->currentData().toString()=="auto");});
    auto *metricsStyle=new QComboBox(&dialog);metricsStyle->addItem(ltr("Text"),"text");metricsStyle->addItem(ltr("Circular indicators"),"circular");metricsStyle->addItem(ltr("Marbles"),"marbles");metricsStyle->setCurrentIndex(metricsStyle->findData(d.metricsStyle));form->addRow(ltr("System indicators"),metricsStyle);
    auto *iconRow=new QWidget(&dialog);auto *iconLayout=new QHBoxLayout(iconRow);iconLayout->setContentsMargins(0,0,0,0);
    auto *logoutIcon=new QLineEdit(d.logoutIcon,iconRow);auto *browse=new QPushButton(ltr("Choose file"),iconRow);auto *reset=new QPushButton(ltr("Restore"),iconRow);iconLayout->addWidget(logoutIcon);iconLayout->addWidget(browse);iconLayout->addWidget(reset);form->addRow(ltr("Logout icon"),iconRow);
    QObject::connect(browse,&QPushButton::clicked,&dialog,[=,&dialog]{auto path=QFileDialog::getOpenFileName(&dialog,ltr("Logout icon"),logoutIcon->text(),"Images (*.svg *.png *.webp *.jpg)");if(!path.isEmpty())logoutIcon->setText(path);});
    QObject::connect(reset,&QPushButton::clicked,logoutIcon,&QLineEdit::clear);
    auto *layout=new QComboBox(&dialog);
    layout->addItem(ltr("Fan"),"fan");layout->addItem(ltr("Grid"),"grid");layout->addItem(ltr("Vertical list"),"stack");layout->addItem(ltr("Arc"),"arc");
    layout->setCurrentIndex(layout->findData(d.layout));form->addRow(ltr("Category layout"),layout);
    auto *overflow=new QComboBox(&dialog);
    overflow->addItem("Luvarek Carousel","carousel");overflow->addItem("Luvarek Expand","expand");overflow->addItem("Luvarek Nova","nova");
    overflow->setCurrentIndex(overflow->findData(d.overflow));form->addRow(ltr("Dock overflow"),overflow);
    auto *description=new QLabel(&dialog);description->setWordWrap(true);form->addRow(description);
    auto describe=[=]{const auto id=overflow->currentData().toString();description->setText(id=="expand"?ltr("Show more categories in two rows."):id=="nova"?ltr("Drop floating icons with gravity and bounce. Without animation, show two rows."):ltr("Browse categories with arrows or the mouse wheel."));};
    QObject::connect(overflow,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){describe();});describe();
    auto *zoom=new QSpinBox(&dialog);zoom->setRange(100,200);zoom->setSingleStep(10);zoom->setSuffix(" %");zoom->setValue(d.zoom);form->addRow(ltr("Icon magnification"),zoom);
    auto *shape=new QComboBox(&dialog);
    shape->addItem(ltr("Original icons"),"native");shape->addItem(ltr("Square icons"),"square");shape->addItem(ltr("Rounded icons"),"rounded");shape->addItem(ltr("Marbles"),"marbles");
    shape->setCurrentIndex(shape->findData(d.iconShape));form->addRow(ltr("Icon shape"),shape);
    auto *names=new QCheckBox(ltr("Show category names"),&dialog);names->setChecked(d.names);form->addRow(names);
    auto *animate=new QCheckBox(ltr("Animate icons (needs the compositor, XRender or OpenGL)"),&dialog);animate->setChecked(d.animate);form->addRow(animate);
    auto *typeToSearch=new QCheckBox(ltr("Type to search applications while the pointer rests on the categories"),&dialog);typeToSearch->setChecked(d.typeToSearch);form->addRow(typeToSearch);
    auto placement=[&](const QString &label,const QString &value){auto *box=new QComboBox(&dialog);box->addItem(ltr("Integrated"),"integrated");box->addItem(ltr("Independent"),"independent");box->addItem(ltr("Hidden"),"hidden");box->setCurrentIndex(box->findData(value));form->addRow(label,box);return box;};
    auto *left=placement(ltr("Left module"),d.left);auto *tray=placement(ltr("System tray"),d.tray);
    auto check=[&](const QString &label,bool value){auto *box=new QCheckBox(label,&dialog);box->setChecked(value);form->addRow(box);return box;};
    auto *menu=check(ltr("Menu"),d.menu);auto *workspaces=check(ltr("Virtual desktops"),d.workspaces);
    auto *cpu=check("CPU",d.cpu);auto *ram=check(ltr("RAM"),d.ram);auto *temp=check(ltr("Temperature"),d.temperature);
    auto *genesis=check("Luvarek Genesis",d.genesis);
    auto *rotation=check(ltr("Rotate icons"),d.genesisRotation);
    auto spin=[&](const QString &label,int low,int high,int value){auto *b=new QSpinBox(&dialog);b->setRange(low,high);b->setValue(value);form->addRow(label,b);return b;};
    auto *duration=spin(ltr("Startup animation duration (seconds)"),2,5,d.genesisDuration);
    auto *gravity=spin(ltr("Gravity"),10,100,d.genesisGravity);auto *bounce=spin(ltr("Bounce"),0,100,d.genesisBounce);
    auto *preview=new QPushButton(ltr("Preview Genesis"),&dialog);form->addRow(preview);QObject::connect(preview,&QPushButton::clicked,&dialog,[]{QProcess::startDetached(sibling("luvarek-panel"),{"--genesis-preview"});});
    // 0.1.6-dev8: the panel plays the preview from the saved settings and silently skips it
    // without a dock or animation, so the button says why instead of doing nothing.
    auto updatePreview=[=]{
        const bool ok=d.mode!="panel"&&d.animate&&mode->currentData().toString()!="panel"&&animate->isChecked();
        preview->setEnabled(ok);
        preview->setToolTip(ok?ltr("Plays Genesis with the saved settings."):ltr("Needs a dock and animated icons, with the compositor running. Save the settings first."));
    };
    QObject::connect(mode,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){updatePreview();});
    QObject::connect(animate,&QCheckBox::toggled,&dialog,[=](bool){updatePreview();});
    updatePreview();
    // Reuse the existing controls; the section order does not change their saved keys.
    auto *sections=new QWidget(scroll);auto *stack=new QVBoxLayout(sections);stack->setContentsMargins(0,0,0,0);
    auto section=[&](const QString &title,std::initializer_list<QWidget*> controls){
        auto *group=new QGroupBox(title,sections);auto *fields=new QFormLayout(group);fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for(auto *w:controls){auto r=form->takeRow(w);if(r.labelItem){auto *label=r.labelItem->widget();delete r.labelItem;fields->addRow(label,w);}else fields->addRow(w);delete r.fieldItem;}
        stack->addWidget(group);return fields;
    };
    section(ltr("Desktop mode"),{mode});section(ltr("Dock presentation"),{presentation});
    auto *appearanceFields=section(ltr("Appearance"),{});auto *appearance=new DockAppearanceEditor(d.appearance,sections);appearanceFields->addRow(appearance);
    auto enabled=[=]{appearance->setEnabled(mode->currentData().toString()=="dock"&&presentation->currentData().toString()!="complete");};
    QObject::connect(mode,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){enabled();});QObject::connect(presentation,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[=](int){enabled();});enabled();
    section(ltr("Modules"),{left,menu,workspaces});section(ltr("Icons"),{shape,zoom,iconRow});
    section(ltr("System indicators"),{metricsStyle,cpu,ram,temp});section(ltr("Categories"),{layout,overflow,description,names,typeToSearch,popupClose,popupDelay});
    section(ltr("Open applications module"),{tasksWhenEmpty});section(ltr("System tray"),{tray});
    section(ltr("Animations"),{animate,genesis,rotation,duration,gravity,bounce,preview});
    auto *dimensions=section(ltr("Dimensions and position"),{edge,hint});auto *dimensionsHint=new QLabel(ltr("Panel dimensions and position are set on the Panel settings page."),sections);dimensionsHint->setWordWrap(true);dimensions->addRow(dimensionsHint);
    section(ltr("Lock dock"),{locked});section(ltr("Restore"),{restoreLayout});stack->addStretch();
    auto *oldPage=scroll->takeWidget();scroll->setWidget(sections);delete oldPage;page=sections;
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);outer->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    {
        const int margins=outer->contentsMargins().top()+outer->contentsMargins().bottom()+outer->spacing();
        const int wanted=page->sizeHint().height()+buttons->sizeHint().height()+margins;
        const QScreen *screen=parent&&parent->screen()?parent->screen():QGuiApplication::primaryScreen();
        const int room=screen?clientAreaFor(screen->availableGeometry()).height()-16:wanted;
        const int width=screen?std::min(720,screen->availableGeometry().width()-32):720;
        dialog.resize(width,std::min(wanted,std::max(240,room)));
    }
    if(dialog.exec()==QDialog::Accepted){DockSettings next=d;next.modularEdge=edge->currentData().toString();next.appearance=appearance->result();next.locked=locked->isChecked();next.presentation=presentation->currentData().toString();next.metricsStyle=metricsStyle->currentData().toString();next.logoutIcon=logoutIcon->text();next.iconShape=shape->currentData().toString();next.mode=mode->currentData().toString();next.layout=layout->currentData().toString();next.overflow=overflow->currentData().toString();next.zoom=zoom->value();next.names=names->isChecked();next.animate=animate->isChecked();next.typeToSearch=typeToSearch->isChecked();next.tasksWhenEmpty=tasksWhenEmpty->currentData().toString();next.popupClose=popupClose->currentData().toString();next.popupDelay=popupDelay->value();next.left=left->currentData().toString();next.tray=tray->currentData().toString();next.menu=menu->isChecked();next.workspaces=workspaces->isChecked();next.cpu=cpu->isChecked();next.ram=ram->isChecked();next.temperature=temp->isChecked();next.genesis=genesis->isChecked();next.genesisRotation=rotation->isChecked();next.genesisDuration=duration->value();next.genesisGravity=gravity->value();next.genesisBounce=bounce->value();next.write(s);
        if(s.status()!=QSettings::NoError){QMessageBox::warning(parent,"Luvarek Dock - Panel",ltr("Could not save desktop settings"));return;}
        // Send a reload to the current session, not a second panel process.
        // The file watcher remains a fallback when Config is used outside Luvarek.
        QProcess::startDetached(sibling("luvarek-panel"), {"--reload"});
    }
}
}
