/* SPDX-License-Identifier: BSD-2-Clause.  What FreeBSD libcrypt (upstream/freebsd-libcrypt) needs from a system header, on libSystem. */
#pragma once
#include <stddef.h>
extern unsigned long strtoul(const char *, char **, int);
#define alloca __builtin_alloca
