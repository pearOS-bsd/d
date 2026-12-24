/* SPDX-License-Identifier: BSD-2-Clause */
/* os_log for the build of mDNSResponder: the header of Apple's libsystem_trace is not open.  Messages go nowhere (the daemon logs errors through syslog). */
#ifndef PEAR_OS_LOG_H
#define PEAR_OS_LOG_H
#include <stdint.h>
#include <stdbool.h>
typedef struct os_log_s *os_log_t;
typedef uint8_t os_log_type_t;
#define OS_LOG_TYPE_DEFAULT 0
#define OS_LOG_TYPE_INFO    1
#define OS_LOG_TYPE_DEBUG   2
#define OS_LOG_TYPE_ERROR   16
#define OS_LOG_TYPE_FAULT   17
#define OS_LOG_DEFAULT ((os_log_t)0)
#define OS_LOG_DISABLED ((os_log_t)0)
static inline os_log_t os_log_create(const char *s, const char *c) { (void)s; (void)c; return 0; }
static inline void pear_log_nop(os_log_t l, ...) { (void)l; }
#define os_log_type_enabled(l, t) ((void)(l), (void)(t), false)
#define os_log_debug_enabled(l) false
#define os_log_info_enabled(l) false
#define os_log_with_type(l, t, ...) do { (void)(t); pear_log_nop((l), __VA_ARGS__); } while (0)
#define os_log(l, ...) pear_log_nop((l), __VA_ARGS__)
#define os_log_info(l, ...) pear_log_nop((l), __VA_ARGS__)
#define os_log_debug(l, ...) pear_log_nop((l), __VA_ARGS__)
#define os_log_error(l, ...) pear_log_nop((l), __VA_ARGS__)
#define os_log_fault(l, ...) pear_log_nop((l), __VA_ARGS__)
#endif
