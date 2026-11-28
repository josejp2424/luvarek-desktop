/* EssoraPolkit shared declarations */
#ifndef __ESSORA_POLKIT_H__
#define __ESSORA_POLKIT_H__

#include <gtk/gtk.h>

void show_msg(GtkWindow* parent, GtkMessageType type, const char* msg);

gboolean policykit_agent_init(void);
void policykit_agent_finalize(void);

#endif /* __ESSORA_POLKIT_H__ */
