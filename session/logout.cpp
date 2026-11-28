// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "../core/i18n.hpp"
#include "core.hpp"
#include "logoutbackground.hpp"
#include "panelsettings.hpp"
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusError>
#include <QCursor>
#include <QHash>
#include <QPolygonF>
#include <QSizePolicy>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLocalSocket>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QFont>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <array>
#include <initializer_list>
#include <cmath>
#include <utility>
#include <QTemporaryDir>

namespace {
enum Action { PowerOff, Reboot, LogOut, Cancel };
enum Word { Prompt, Power, Restart, Logout, Back, ConfirmPower, ConfirmRestart,
            ConfirmLogout, Save, Failed, TestDisabled, NoSession, Waiting };
// English fallback; the original artwork remains available as a fallback.
QString trLogout(Word key)
{
    // dev36: the translations are in translations/luvarek_<lang>.ts.
    static const char* const messages[] = {LTR_NOOP("What would you like to do?"),LTR_NOOP("Shut down"),LTR_NOOP("Restart"),LTR_NOOP("Log out"),LTR_NOOP("Cancel"),LTR_NOOP("Shut down the computer?"),LTR_NOOP("Restart the computer?"),LTR_NOOP("Log out of this session?"),LTR_NOOP("Save your work before continuing."),LTR_NOOP("The operation could not be completed."),LTR_NOOP("Power actions are disabled in the test session."),LTR_NOOP("Could not contact Luvarek Session."),LTR_NOOP("Please wait…")};
    return luvarek::ltr(messages[key]);
}

QPolygonF polygon(std::initializer_list<QPointF> points)
{
    QPolygonF result;
    for(const auto& point:points)result.append(point);
    return result;
}

QIcon actionIcon(Action action,bool themed=false)
{
    QPixmap pix(108,108);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(Qt::NoPen);
    const auto palette=QApplication::palette();
    p.setBrush(themed?palette.color(QPalette::Button):QColor("#1e3732"));
    p.drawRoundedRect(QRectF(0,0,54,54),14,14);
    std::array<QColor,4> colors{QColor("#e58b8b"), QColor("#91b6d8"), QColor("#a1c124"), QColor("#bacbd0")};
    if(themed){colors[1]=palette.color(QPalette::Highlight);colors[2]=palette.color(QPalette::Highlight);colors[3]=palette.color(QPalette::ButtonText);if(palette.color(QPalette::Button).lightness()>150)colors[0]=QColor("#a83434");}
    p.setPen(QPen(colors.at(action),2.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    if (action == PowerOff) {
        p.drawArc(QRectF(16,15,22,24), 135*16, 270*16);
        p.drawLine(QPointF(27,12),QPointF(27,26));
    } else if (action == Reboot) {
        p.drawArc(QRectF(15,15,24,24), 45*16, 292*16);
        p.drawPolyline(polygon({{38,12},{38,23},{28,23}}));
    } else if (action == LogOut) {
        p.drawPolyline(polygon({{25,15},{17,15},{17,39},{25,39}}));
        p.drawLine(QPointF(24,27),QPointF(39,27));
        p.drawPolyline(polygon({{32,20},{39,27},{32,34}}));
    } else {
        p.drawLine(QPointF(19,19),QPointF(35,35));
        p.drawLine(QPointF(35,19),QPointF(19,35));
    }
    p.end();
    pix.setDevicePixelRatio(2);
    return QIcon(pix);
}

class Header final : public QWidget {
    QImage photo; int darkness=30;
public:
    explicit Header(QImage image,int dark,QWidget* parent=nullptr): QWidget(parent),photo(std::move(image)),darkness(dark) {
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setAccessibleName("LUVAREK Desktop Environment");
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        p.scale(width()/730.0,height()/227.0);
        if(!photo.isNull()) { luvarek::paintLogoutPhoto(p,QRectF(0,0,730,227),photo,darkness); } else {
        QLinearGradient gradient(0,0,0,227);
        gradient.setColorAt(0,QColor("#0c1c1d"));
        gradient.setColorAt(.58,QColor("#305544"));
        gradient.setColorAt(1,QColor("#3c684d"));
        p.fillRect(QRectF(0,0,730,227),gradient);
        p.setPen(QPen(QColor(161,193,36,38),1.6)); p.setBrush(Qt::NoBrush);
        for(int i=0;i<7;++i) {
            QPolygonF hex;
            for(int k=0;k<6;++k){const double a=(30+60*k)*3.141592653589793/180.;hex<<QPointF(28+i*118+33*std::cos(a),47+33*std::sin(a));}
            p.drawPolygon(hex);
        }
        p.setPen(Qt::NoPen);p.setBrush(QColor("#234b40"));
        p.drawPolygon(polygon({{0,188},{112,100},{210,166},{290,98},{383,158},{585,79},{650,123},{730,111},{730,227},{0,227}}));
        p.setBrush(QColor("#132c28"));
        p.drawPolygon(polygon({{0,221},{142,154},{280,201},{427,140},{579,194},{730,127},{730,227},{0,227}}));
        }
        QFont font=QApplication::font();font.setPixelSize(33);font.setWeight(QFont::Normal);font.setLetterSpacing(QFont::AbsoluteSpacing,5.5);
        p.setFont(font);p.setPen(photo.isNull()?QColor("#e0ebe6"):QColor("#ffffff"));p.drawText(QRectF(0,36,730,48),Qt::AlignCenter,"LUVAREK");
        font.setPixelSize(16);font.setLetterSpacing(QFont::AbsoluteSpacing,0);p.setFont(font);p.setPen(photo.isNull()?QColor("#b5c9c1"):QColor("#e8e8ec"));
        p.drawText(QRectF(0,84,730,25),Qt::AlignCenter,"Desktop Environment");
    }
};

class LogoutDialog final : public QDialog {
    QStackedWidget* pages;
    QLabel *question, *status;
    QPushButton *confirm, *back;
    std::array<QToolButton*,4> actions{};
    Action pending=Cancel;
    bool busy=false;
    bool dryRun=false;
    bool themed=false;

    void select(Action action) {
        if(busy)return;
        if(action==Cancel){reject();return;}
        pending=action;
        const std::array<Word,3> questions{ConfirmPower,ConfirmRestart,ConfirmLogout};
        const std::array<Word,3> labels{Power,Restart,Logout};
        question->setText(trLogout(questions.at(action)));
        confirm->setText(trLogout(labels.at(action)));
        confirm->setIcon(actionIcon(action,themed));
        status->clear();
        pages->setCurrentIndex(1);
        back->setFocus(Qt::OtherFocusReason); // never preselect a destructive action
    }
    void returnToActions() {
        if(busy)return;
        pending=Cancel;status->clear();pages->setCurrentIndex(0);
        actions[Cancel]->setFocus(Qt::OtherFocusReason);
    }
    void setBusy(bool value) {
        busy=value;confirm->setEnabled(!value);back->setEnabled(!value);
    }
    void failure(const QString& detail) {
        setBusy(false);
        status->setText(trLogout(Failed)+"\n"+detail);
        if(!isVisible()){showCentered();back->setFocus(Qt::OtherFocusReason);}
    }
    void execute() {
        if(busy||pending==Cancel)return;
        if(dryRun || (pending!=LogOut && qEnvironmentVariableIntValue("LUVAREK_TEST_SESSION")!=0)) {
            status->setText(trLogout(TestDisabled));return;
        }
        setBusy(true);status->setText(trLogout(Waiting));
        if(pending==LogOut) {
            const auto name=qEnvironmentVariable("LUVAREK_SESSION_SOCKET");
            if(name.isEmpty()){failure(trLogout(NoSession));return;}
            auto* socket=new QLocalSocket(this);
            connect(socket,&QLocalSocket::connected,this,[this,socket]{socket->disconnectFromServer();accept();});
            connect(socket,&QLocalSocket::errorOccurred,this,[this,socket](QLocalSocket::LocalSocketError){failure(trLogout(NoSession)+"\n"+socket->errorString());socket->deleteLater();});
            QTimer::singleShot(3000,socket,[this,socket]{if(socket->state()==QLocalSocket::ConnectingState){socket->abort();failure(trLogout(NoSession));socket->deleteLater();}});
            socket->connectToServer(name);
            return;
        }
        // Elogind and systemd-logind implement the same system-bus API.
        // Request interactive authorization; never spawn sudo, force shutdown
        // or bypass polkit if access is denied.
        auto message=QDBusMessage::createMethodCall("org.freedesktop.login1","/org/freedesktop/login1","org.freedesktop.login1.Manager",pending==PowerOff?"PowerOff":"Reboot");
        message << true;
        // Let a real Polkit authentication dialog take focus above the desktop.
        hide();
        auto* watcher=new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message,120000),this);
        connect(watcher,&QDBusPendingCallWatcher::finished,this,[this](QDBusPendingCallWatcher* call){
            const QDBusPendingReply<> reply=*call;
            call->deleteLater();
            if(reply.isError())failure(reply.error().message());else accept();
        });
    }
public:
    explicit LogoutDialog(bool test):QDialog(nullptr,Qt::Dialog|Qt::FramelessWindowHint|Qt::X11BypassWindowManagerHint|Qt::WindowStaysOnTopHint),dryRun(test) {
        setWindowTitle("Luvarek Logout");setObjectName("logoutDialog");
        setAttribute(Qt::WA_StyledBackground,true);
        // The WM currently ignores generic Motif no-decoration hints. Use an
        // explicit override-redirect only for this trusted session popup.
        // No focus-stealing timer or separate QMessageBox is used.
        QSettings appearance(luvarek::configDir()+"/desktop.conf",QSettings::IniFormat);
        const auto pal=palette();
        auto photo=luvarek::softenLogoutImage(luvarek::logoutImage(luvarek::logoutWallpaper(appearance.value("Logout/Background","desktop").toString(),appearance.value("Logout/Image").toString())),appearance.value("Logout/Blur",false).toBool());
        themed=!photo.isNull();
        QString sheet=QStringLiteral(
            "QDialog#logoutDialog {background:#132622;color:#e2ebe7;}"
            "QLabel {color:#dce8e3;background:transparent;}"
            "QToolButton {background:transparent;border:1px solid transparent;border-radius:12px;padding:5px;color:#dce8e3;font-size:12px;}"
            "QToolButton:hover,QToolButton:focus {background:#1a322d;border:1px solid #52744c;}"
            "QPushButton {background:#203a33;color:#dce8e3;border:1px solid #36554b;border-radius:8px;padding:7px 18px;}"
            "QPushButton:hover,QPushButton:focus {border-color:#a1c124;}"
            "QPushButton#confirmAction {background:#a1c124;color:#132622;border-color:#a1c124;}"
            "QPushButton:disabled {background:#26342e;color:#84938b;}"
        );
        if(themed){
            const auto bg=pal.color(QPalette::Window),fg=pal.color(QPalette::WindowText),button=pal.color(QPalette::Button),accent=pal.color(QPalette::Highlight),mid=pal.color(QPalette::Mid);
            sheet=QString("QDialog#logoutDialog{background:%1;color:%2;} QLabel{color:%2;background:transparent;} QToolButton{background:transparent;border:1px solid transparent;border-radius:12px;padding:5px;color:%2;font-size:12px;} QToolButton:hover,QToolButton:focus{background:%3;border-color:%4;} QPushButton{background:%3;color:%2;border:1px solid %5;border-radius:8px;padding:7px 18px;} QPushButton:hover,QPushButton:focus{border-color:%4;} QPushButton#confirmAction{background:%4;color:%6;border-color:%4;} QPushButton:disabled{color:%5;}").arg(bg.name(),fg.name(),button.name(),accent.name(),mid.name(),pal.color(QPalette::HighlightedText).name());
        }
        setStyleSheet(sheet);
        auto* outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);outer->setSpacing(0);
        auto* header=new Header(std::move(photo),appearance.value("Logout/Darkness",30).toInt(),this);outer->addWidget(header,227);
        pages=new QStackedWidget(this);outer->addWidget(pages,180);
        auto* choice=new QWidget;auto* choiceLayout=new QVBoxLayout(choice);choiceLayout->setContentsMargins(14,12,14,12);choiceLayout->setSpacing(10);
        auto* prompt=new QLabel(trLogout(Prompt));prompt->setAlignment(Qt::AlignCenter);QFont bold=prompt->font();bold.setPixelSize(17);bold.setWeight(QFont::DemiBold);prompt->setFont(bold);choiceLayout->addWidget(prompt);
        auto* buttons=new QHBoxLayout;buttons->setSpacing(8);
        const std::array<Word,4> names{Power,Restart,Logout,Back};
        for(int i=0;i<4;++i){auto* button=new QToolButton;actions[i]=button;button->setText(trLogout(names[i]));button->setAccessibleName(button->text());button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);button->setIcon(actionIcon(Action(i),themed));button->setIconSize(QSize(54,54));button->setAutoRaise(true);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);buttons->addWidget(button,1);connect(button,&QToolButton::clicked,this,[this,i]{select(Action(i));});}
        choiceLayout->addLayout(buttons,1);pages->addWidget(choice);
        auto* verify=new QWidget;auto* v=new QVBoxLayout(verify);v->setContentsMargins(22,9,22,10);v->setSpacing(5);
        question=new QLabel;question->setAlignment(Qt::AlignCenter);question->setFont(bold);question->setWordWrap(true);v->addWidget(question);
        auto* hint=new QLabel(trLogout(Save));hint->setAlignment(Qt::AlignCenter);hint->setWordWrap(true);v->addWidget(hint);
        status=new QLabel;status->setTextFormat(Qt::PlainText);status->setAlignment(Qt::AlignCenter);status->setWordWrap(true);status->setMaximumHeight(65);status->setStyleSheet("color:#d7b991;font-size:12px;");v->addWidget(status,1);
        auto* controls=new QHBoxLayout;controls->addStretch();back=new QPushButton(trLogout(Back));confirm=new QPushButton;confirm->setObjectName("confirmAction");confirm->setIconSize(QSize(20,20));back->setAutoDefault(false);confirm->setAutoDefault(false);controls->addWidget(back);controls->addWidget(confirm);controls->addStretch();v->addLayout(controls);pages->addWidget(verify);
        connect(back,&QPushButton::clicked,this,[this]{returnToActions();});connect(confirm,&QPushButton::clicked,this,[this]{execute();});
        resize(730,407);
    }
    void showCentered() {
        auto* screen=QGuiApplication::screenAt(QCursor::pos());if(!screen)screen=QGuiApplication::primaryScreen();
        if(screen){const auto r=screen->availableGeometry();const auto w=qMin(730,qMax(1,r.width()-16));const auto h=qMin(407,qMax(1,r.height()-16));resize(w,h);move(r.center()-rect().center());}
        show();raise();activateWindow();
        if(pages->currentIndex()==0)actions[Cancel]->setFocus(Qt::OtherFocusReason);else back->setFocus(Qt::OtherFocusReason);
    }
    void reject() override {
        if(busy)return;
        if(pages->currentIndex()==1){returnToActions();return;}
        QDialog::reject();
    }
    bool selfTest() {
        QTemporaryDir dir;if(!dir.isValid())return false;
        QImage fixture(320,180,QImage::Format_RGB32);fixture.fill(Qt::white);
        const auto file=dir.filePath("wallpaper.png");if(!fixture.save(file))return false;
        auto photo=luvarek::logoutImage(luvarek::logoutWallpaper("custom",file));
        if(photo.isNull()||!luvarek::logoutImage(luvarek::logoutWallpaper("default",file)).isNull())return false;
        QImage cropped(320,100,QImage::Format_RGB32);cropped.fill(Qt::black);
        {QPainter p(&cropped);luvarek::paintLogoutPhoto(p,QRectF(cropped.rect()),photo,30);}
        if(cropped.pixelColor(160,50).red()<100||cropped.pixelColor(160,50).red()>200)return false;
        if(pages->currentIndex()!=0)return false;
        actions[Reboot]->click();if(pages->currentIndex()!=1||pending!=Reboot)return false;
        confirm->click();if(busy||status->text()!=trLogout(TestDisabled))return false;
        back->click();if(pages->currentIndex()!=0)return false;
        actions[PowerOff]->click();if(pending!=PowerOff)return false;
        reject();if(pages->currentIndex()!=0)return false;
        actions[LogOut]->click();confirm->click();return pages->currentIndex()==1&&!busy&&status->text()==trLogout(TestDisabled);
    }
};
}

int main(int argc,char** argv)
{
    QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);luvarek::setupApplication();luvarek::installAppearance(app);
    const bool test=app.arguments().contains("--self-test");
    LogoutDialog dialog(test);QObject::connect(&dialog,&QDialog::finished,&app,&QCoreApplication::quit);dialog.showCentered();
    if(test)QTimer::singleShot(0,&app,[&]{app.exit(dialog.selfTest()?0:1);});
    return app.exec();
}
