/*
 * EssoraPolkit
 * Fork of lxpolkit from LXDE/lxsession.
 *
 * Original work: Copyright 2010 - 2011 PCMan <pcman.tw@gmail.com>
 * Essora modifications: Copyright josejp2424 for Essora Linux.
 *
 * License: GPL-2.0-or-later. See COPYING.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <gtk/gtk.h>
#include <glib/gi18n.h>
#include <sys/types.h>
#include <unistd.h>

#include "essorapolkit-listener.h"

static PolkitAgentListener *listener = NULL;
static PolkitSubject *session = NULL;
static gpointer registration_handle = NULL;

void show_msg(GtkWindow* parent, GtkMessageType type, const char* msg)
{
    GtkWidget* dlg = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL, type,
                                            GTK_BUTTONS_OK, "%s", msg ? msg : "");
    const char* title = NULL;
    switch(type)
    {
    case GTK_MESSAGE_ERROR:
        title = _("Error");
        break;
    case GTK_MESSAGE_INFO:
        title = _("Information");
        break;
    default:
        break;
    }
    if(title)
        gtk_window_set_title(GTK_WINDOW(dlg), title);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static PolkitSubject* essora_get_polkit_subject(GError **error)
{
    PolkitSubject *subject = NULL;
    const gchar *xdg_session_id = g_getenv("XDG_SESSION_ID");

    /* Essora/OpenRC/elogind fix:
     * Prefer the already exported elogind session id.  The older LXDE code
     * used polkit_unix_session_new_for_process_sync(), which on some Devuan
     * systems asks ConsoleKit first and fails with:
     * org.freedesktop.ConsoleKit was not provided by any .service files
     */
    if(xdg_session_id && *xdg_session_id)
    {
        subject = polkit_unix_session_new(xdg_session_id);
        if(subject && POLKIT_IS_SUBJECT(subject))
            return subject;
        if(subject)
        {
            g_object_unref(subject);
            subject = NULL;
        }
    }

    /* Fallback: ask polkit for the current process session.  On systems
     * compiled with elogind support this should resolve unix-session:N.
     * If this fails because polkit was built only for ConsoleKit, we do not
     * use it as the only path.
     */
    subject = polkit_unix_session_new_for_process_sync(getpid(), NULL, NULL);
    if(subject && POLKIT_IS_SUBJECT(subject))
        return subject;
    if(subject)
    {
        g_object_unref(subject);
        subject = NULL;
    }

    /* Last fallback: use current process owner. */
    subject = polkit_unix_process_new_for_owner(getpid(), 0, getuid());
    if(subject && POLKIT_IS_SUBJECT(subject))
        return subject;
    if(subject)
    {
        g_object_unref(subject);
        subject = NULL;
    }

    g_set_error(error, POLKIT_ERROR, POLKIT_ERROR_FAILED,
                "Unable to determine a valid PolicyKit subject. Check elogind session tracking and DBus session variables.");
    return NULL;
}

gboolean policykit_agent_init(void)
{
    GError* err = NULL;

    listener = essorapolkit_listener_new();
    session = essora_get_polkit_subject(&err);
    if(session == NULL)
    {
        const gchar *msg = err ? err->message : _("Unable to determine the current PolicyKit session.");
        show_msg(NULL, GTK_MESSAGE_ERROR, msg);
        if(err)
            g_error_free(err);
        if(listener)
            g_object_unref(listener);
        listener = NULL;
        return FALSE;
    }

    {
        gchar *subject_str = polkit_subject_to_string(session);
        g_message("EssoraPolkit registering authentication agent for %s", subject_str ? subject_str : "unknown-subject");
        g_free(subject_str);
    }

    /* Use the modern API.  The old polkit_agent_register_listener() is
     * deprecated and on newer polkit/elogind setups can silently leave the
     * agent unusable for udisks/pkexec.
     */
    registration_handle = polkit_agent_listener_register(listener,
                                                         POLKIT_AGENT_REGISTER_FLAGS_NONE,
                                                         session,
                                                         NULL,
                                                         NULL,
                                                         &err);
    if(registration_handle == NULL)
    {
        const gchar *msg = err ? err->message : _("Unable to register EssoraPolkit authentication agent.");
        show_msg(NULL, GTK_MESSAGE_ERROR, msg);
        if(err)
            g_error_free(err);
        if(listener)
            g_object_unref(listener);
        if(session)
            g_object_unref(session);
        listener = NULL;
        session = NULL;
        return FALSE;
    }

    return TRUE;
}

void policykit_agent_finalize(void)
{
    if(registration_handle)
        polkit_agent_listener_unregister(registration_handle);
    if(listener)
        g_object_unref(listener);
    if(session)
        g_object_unref(session);
    registration_handle = NULL;
    listener = NULL;
    session = NULL;
}

static GOptionEntry option_entries[] =
{
    { NULL }
};

int main(int argc, char** argv)
{
    GError* err = NULL;

#ifdef ENABLE_NLS
    bindtextdomain(GETTEXT_PACKAGE, PACKAGE_LOCALE_DIR);
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    textdomain(GETTEXT_PACKAGE);
#endif

    if(G_UNLIKELY(!gtk_init_with_args(&argc, &argv, "", option_entries, GETTEXT_PACKAGE, &err)))
    {
        g_printerr("Error: %s\n", err ? err->message : "Unable to initialize GTK");
        if(err)
            g_error_free(err);
        return 1;
    }

    if(!policykit_agent_init())
        return 1;

    gtk_main();
    policykit_agent_finalize();
    return 0;
}
