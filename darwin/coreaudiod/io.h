/* IO contexts of coreaudiod: the shared memory and the IO cycle.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_IO_H
#define PEAR_COREAUDIOD_IO_H
#include "mach.h"

void io_init(void);
int io_context_create(int device, u32 *id);	/* device: an index into devices[] */
void io_context_destroy(u32 id);
void io_set_control_port(u32 id, u32 port);
int io_start(u32 id, const unsigned int token[8], u32 client_port, u32 wake_sem, u32 done_sem, u32 *server_port, u32 *memory, u32 *size);	/* wake_sem 0: the message mode */
int io_stop(u32 id);
int io_device(u32 id);				/* the device of a context, -1: no such context */
u32 io_frames(u32 id);				/* its IO buffer size */
void io_set_frames(u32 id, u32 frames);
#endif
