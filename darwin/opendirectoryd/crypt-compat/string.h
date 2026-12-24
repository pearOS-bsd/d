/* SPDX-License-Identifier: BSD-2-Clause.  What FreeBSD libcrypt (upstream/freebsd-libcrypt) needs from a system header, on libSystem. */
#pragma once
#include <stddef.h>
extern void *memcpy(void *, const void *, size_t);
extern void *memset(void *, int, size_t);
extern size_t strlen(const char *);
extern int strncmp(const char *, const char *, size_t);
extern size_t strcspn(const char *, const char *);
extern char *stpcpy(char *, const char *);
extern char *stpncpy(char *, const char *, size_t);
static inline void explicit_bzero(void *p, size_t n) { volatile unsigned char *c = p; while (n--) *c++ = 0; }
