/* The clients of coreaudiod and their property listeners: a change is told with the message of the Mac (1010500, HALC's __XObject_PropertyListener).  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_NOTIFY_H
#define PEAR_COREAUDIOD_NOTIFY_H
#include "objects.h"

void notify_init(void);
void client_open(u32 pid, u32 port);		/* System_Open: the port the client listens on for notifications */
void client_close(u32 pid);
void listener_add(u32 pid, u32 obj, struct address a);
void listener_remove(u32 pid, u32 obj, struct address a);
void notify(u32 obj, const struct address *changed, u32 count);	/* from any thread */
void notify_one(u32 obj, u32 selector, u32 scope);		/* one address, element 0 */
#endif
