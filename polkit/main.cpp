// SPDX-License-Identifier: GPL-3.0-or-later
// Authentication flow and session selection informed by EssoraPolkit/lxpolkit.
// Original LXDE/PCMan contributors and Essora modifications: see legacy-credits/.
// No privileged helper, password storage, or authentication policy is implemented here.
#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE 1
#include <polkitagent/polkitagent.h>
#include "../core/i18n.hpp"
#include <unistd.h>
#include <pwd.h>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QVector>
#include <QLocale>
#include <csignal>
#include <cstdio>
#include "core.hpp"
#include "appearance.hpp"

namespace {
volatile std::sig_atomic_t stopping = 0;
void signalHandler(int) { stopping = 1; }
QString text(const char *s) { return QString::fromUtf8(s ? s : ""); }

class Request final : public QObject {
public:
    Request(GTask *task, const gchar *action, const gchar *message, const gchar *icon,
            const gchar *cookie, GList *identities)
        : task_(task), cookie_(cookie ? cookie : "")
    {
        dialog_.setWindowTitle(luvarek::ltr("Authentication required"));
        dialog_.setWindowIcon(QIcon::fromTheme(text(icon).isEmpty() ? "dialog-password" : text(icon)));
        dialog_.setWindowFlag(Qt::WindowStaysOnTopHint);
        dialog_.setMinimumWidth(400);
        auto *layout = new QVBoxLayout(&dialog_);
        layout->setContentsMargins(22, 20, 22, 20);
        layout->setSpacing(12);
        auto *messageLabel = new QLabel(text(message));
        messageLabel->setTextFormat(Qt::PlainText); messageLabel->setWordWrap(true);
        layout->addWidget(messageLabel);
        auto *form = new QFormLayout;
        users_ = new QComboBox;
        for (auto *item = identities; item; item = item->next) {
            if (!POLKIT_IS_UNIX_USER(item->data)) continue;
            auto *identity = POLKIT_IDENTITY(item->data);
            const auto uid = polkit_unix_user_get_uid(POLKIT_UNIX_USER(identity));
            const auto *pwd = getpwuid(uid);
            users_->addItem(pwd ? text(pwd->pw_name) : QString::number(uid));
            identities_.append(POLKIT_IDENTITY(g_object_ref(identity)));
            if (uid == getuid()) users_->setCurrentIndex(users_->count() - 1);
        }
        form->addRow(luvarek::ltr("User"), users_);
        prompt_ = new QLabel(luvarek::ltr("Password"));
        prompt_->setTextFormat(Qt::PlainText);
        response_ = new QLineEdit;
        response_->setEchoMode(QLineEdit::Password);
        response_->setEnabled(false);
        form->addRow(prompt_, response_);
        layout->addLayout(form);
        info_ = new QLabel; info_->setTextFormat(Qt::PlainText); info_->setWordWrap(true);
        layout->addWidget(info_);
        auto *details = new QLabel(text(action)); details->setTextFormat(Qt::PlainText);
        details->setWordWrap(true); details->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(details);
        auto *buttons = new QDialogButtonBox;
        ok_ = buttons->addButton(luvarek::ltr("Authenticate"), QDialogButtonBox::AcceptRole);
        auto *cancel = buttons->addButton(luvarek::ltr("Cancel"), QDialogButtonBox::RejectRole);
        ok_->setDefault(true); ok_->setEnabled(false); layout->addWidget(buttons);
        connect(cancel, &QPushButton::clicked, &dialog_, &QDialog::reject);
        connect(&dialog_, &QDialog::rejected, this, [this] { finish(false, true); });
        connect(ok_, &QPushButton::clicked, this, [this] { submit(); });
        connect(response_, &QLineEdit::returnPressed, this, [this] { if (ok_->isEnabled()) submit(); });
        connect(users_, &QComboBox::currentIndexChanged, this, [this](int) { startSession(); });
        cancelTimer_.setInterval(100);
        connect(&cancelTimer_, &QTimer::timeout, this, [this] {
            auto *c = g_task_get_cancellable(task_);
            if (c && g_cancellable_is_cancelled(c)) finish(false, true);
        });
    }
    ~Request() override {
        clearSession();
        for (auto *identity : identities_) g_object_unref(identity);
        g_object_unref(task_);
    }
    void begin() {
        if (identities_.isEmpty()) { finish(false, false); return; }
        dialog_.show(); dialog_.raise(); dialog_.activateWindow();
        cancelTimer_.start(); startSession();
    }
    void cancel() { finish(false, true); }
private:
    GTask *task_;
    QByteArray cookie_;
    QVector<PolkitIdentity *> identities_;
    PolkitAgentSession *session_ = nullptr;
    QDialog dialog_;
    QComboBox *users_ = nullptr;
    QLabel *prompt_ = nullptr, *info_ = nullptr;
    QLineEdit *response_ = nullptr;
    QPushButton *ok_ = nullptr;
    QTimer cancelTimer_;
    bool finished_ = false, waiting_ = false, completed_ = false;
    unsigned generation_ = 0;
    void clearSession() {
        ++generation_;
        if (!session_) return;
        g_signal_handlers_disconnect_by_data(session_, this);
        if (!completed_) polkit_agent_session_cancel(session_);
        g_object_unref(session_); session_ = nullptr;
    }
    void startSession() {
        if (finished_) return;
        clearSession(); completed_ = false; waiting_ = false;
        response_->clear(); response_->setEnabled(false); ok_->setEnabled(false);
        users_->setEnabled(true);
        const int index = users_->currentIndex();
        if (index < 0 || index >= identities_.size()) { finish(false, false); return; }
        session_ = polkit_agent_session_new(identities_.at(index), cookie_.constData());
        if (!session_) { finish(false, false); return; }
        g_signal_connect(session_, "request", G_CALLBACK((+[](PolkitAgentSession *, gchar *prompt, gboolean echo, gpointer data) {
            auto *self = static_cast<Request *>(data);
            self->prompt_->setText(text(prompt)); self->response_->setEchoMode(echo ? QLineEdit::Normal : QLineEdit::Password);
            self->response_->clear(); self->response_->setEnabled(true); self->response_->setFocus();
            self->waiting_ = true; self->ok_->setEnabled(true);
        })), this);
        g_signal_connect(session_, "show-info", G_CALLBACK((+[](PolkitAgentSession *, gchar *message, gpointer data) {
            static_cast<Request *>(data)->info_->setText(text(message));
        })), this);
        g_signal_connect(session_, "show-error", G_CALLBACK((+[](PolkitAgentSession *, gchar *message, gpointer data) {
            static_cast<Request *>(data)->info_->setText(text(message));
        })), this);
        g_signal_connect(session_, "completed", G_CALLBACK((+[](PolkitAgentSession *, gboolean authorized, gpointer data) {
            auto *self = static_cast<Request *>(data);
            self->completed_ = true; self->waiting_ = false; self->ok_->setEnabled(false);
            self->response_->clear(); self->response_->setEnabled(false);
            const auto generation = self->generation_;
            // Do not release a session while its completed signal is being emitted.
            QTimer::singleShot(0, self, [self, authorized, generation] {
                if (self->finished_ || generation != self->generation_) return;
                if (authorized) self->finish(true, false);
                else {
                    self->clearSession();
                    self->info_->setText(luvarek::ltr("Authentication failed. Select Authenticate to try again."));
                    self->users_->setEnabled(true); self->ok_->setEnabled(true);
                }
            });
        })), this);
        polkit_agent_session_initiate(session_);
    }
    void submit() {
        if (finished_) return;
        if (!session_ && !waiting_) { startSession(); return; }
        if (!waiting_ || !session_) return;
        waiting_ = false; ok_->setEnabled(false); users_->setEnabled(false);
        auto bytes = response_->text().toUtf8(); response_->clear(); response_->setEnabled(false);
        polkit_agent_session_response(session_, bytes.constData());
        bytes.fill('\0');
    }
    void finish(bool authorized, bool cancelled);
};
Request *active = nullptr;
void Request::finish(bool authorized, bool cancelled) {
    if (finished_) return;
    finished_ = true; cancelTimer_.stop(); clearSession(); response_->clear(); dialog_.hide();
    if (active == this) active = nullptr;
    if (authorized) g_task_return_boolean(task_, TRUE);
    else g_task_return_new_error(task_, POLKIT_ERROR, cancelled ? POLKIT_ERROR_CANCELLED : POLKIT_ERROR_FAILED,
                                 "%s", cancelled ? "Authentication cancelled" : "Authentication failed");
    deleteLater();
}
}

typedef struct _LuvarekListener { PolkitAgentListener parent; } LuvarekListener;
typedef struct _LuvarekListenerClass { PolkitAgentListenerClass parent; } LuvarekListenerClass;
G_DEFINE_TYPE(LuvarekListener, luvarek_listener, POLKIT_AGENT_TYPE_LISTENER)
static void authenticate(PolkitAgentListener *listener, const gchar *action, const gchar *message,
                         const gchar *icon, PolkitDetails *, const gchar *cookie, GList *identities,
                         GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
    auto *task = g_task_new(listener, cancellable, callback, data);
    // Registration uses the main GLib context, not a worker-thread listener.
    // Fail closed rather than displaying overlapping credential prompts.
    if (active || stopping || (cancellable && g_cancellable_is_cancelled(cancellable))) {
        g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_CANCELLED, "%s", "Authentication agent busy or cancelled");
        g_object_unref(task); return;
    }
    active = new Request(task, action, message, icon, cookie, identities);
    active->begin();
}
static gboolean authenticateFinish(PolkitAgentListener *, GAsyncResult *result, GError **error) {
    return g_task_propagate_boolean(G_TASK(result), error);
}
static void luvarek_listener_class_init(LuvarekListenerClass *klass) {
    auto *listener = POLKIT_AGENT_LISTENER_CLASS(klass);
    listener->initiate_authentication = authenticate;
    listener->initiate_authentication_finish = authenticateFinish;
}
static void luvarek_listener_init(LuvarekListener *) {}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    luvarek::setupApplication(); luvarek::installAppearance(app);
    if (qEnvironmentVariableIsEmpty("DISPLAY") || getuid() == 0) {
        std::fprintf(stderr, "Luvarek Polkit: requires an unprivileged graphical session\n"); return 2;
    }
    const auto sessionId = qgetenv("XDG_SESSION_ID");
    PolkitSubject *subject = nullptr;
    if (!sessionId.isEmpty()) subject = polkit_unix_session_new(sessionId.constData());
    if (!subject) subject = polkit_unix_session_new_for_process_sync(getpid(), nullptr, nullptr);
    // Fallback from the EssoraPolkit OpenRC/SLiM fixes; authority still decides whether to register.
    if (!subject) subject = polkit_unix_process_new_for_owner(getpid(), 0, getuid());
    if (!subject) return 2;
    auto *listener = POLKIT_AGENT_LISTENER(g_object_new(luvarek_listener_get_type(), nullptr));
    GError *error = nullptr;
    auto registration = polkit_agent_listener_register(listener, POLKIT_AGENT_REGISTER_FLAGS_NONE,
                                                         subject, nullptr, nullptr, &error);
    g_object_unref(subject);
    if (!registration) {
        std::fprintf(stderr, "Luvarek Polkit: %s\n", error ? error->message : "registration failed");
        g_clear_error(&error); g_object_unref(listener); return 2;
    }
    std::signal(SIGTERM, signalHandler); std::signal(SIGINT, signalHandler);
    // Qt usually uses the GLib dispatcher on Linux. Also service the default context
    // explicitly for Qt builds configured without it.
    QTimer pump;
    QObject::connect(&pump, &QTimer::timeout, &app, [&] {
        for (int i = 0; i < 32 && g_main_context_pending(nullptr); ++i) g_main_context_iteration(nullptr, FALSE);
        if (stopping) app.quit();
    });
    pump.start(50);
    const int rc = app.exec();
    if (active) active->cancel();
    for (int i = 0; i < 32 && g_main_context_pending(nullptr); ++i) g_main_context_iteration(nullptr, FALSE);
    polkit_agent_listener_unregister(registration); g_object_unref(listener);
    return rc;
}
