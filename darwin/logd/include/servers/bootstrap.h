// SPDX-License-Identifier: BSD-2-Clause
// the bootstrap calls logd uses (libxpc's liblaunch exports them)
#ifndef LOGD_BOOTSTRAP_H
#define LOGD_BOOTSTRAP_H
#include <mach/mach.h>
extern mach_port_t bootstrap_port;
kern_return_t bootstrap_check_in(mach_port_t bp, const char *name, mach_port_t *port);
kern_return_t bootstrap_look_up(mach_port_t bp, const char *name, mach_port_t *port);
#endif
