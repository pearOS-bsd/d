/* IO contexts of coreaudiod: the shared memory and the IO cycle.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_IO_H
#define PEAR_COREAUDIOD_IO_H
#include "mach.h"

void io_init(u32 port_set);
int io_message(u32 *msg);	/* 1: the message was one of the IO's ports */
int io_context_create(u32 *id);
void io_context_destroy(u32 id);
void io_set_control_port(u32 id, u32 port);
int io_start(u32 id, u32 client_port, u32 wake_sem, u32 done_sem, u32 *server_port, u32 *memory, u32 *size);
int io_stop(u32 id);
#endif
