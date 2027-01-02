// SPDX-License-Identifier: BSD-2-Clause
// the Darwin declarations diagnosticd uses (no SDK in the build tree; as the other daemons of d declare them)
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

typedef int kern_return_t, pid_t;
typedef unsigned uid_t, gid_t;
typedef long ssize_t, time_t;
typedef long long off_t;

// libc
int printf(const char *, ...);
int fprintf(void *, const char *, ...);
extern void *__stderrp;
#define stderr __stderrp
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);
int dprintf(int, const char *, ...);
void *calloc(size_t, size_t);
void free(void *);
void exit(int) __attribute__((noreturn));
void *memcpy(void *, const void *, size_t);
void *memchr(const void *, int, size_t);
char *strrchr(const char *, int);
char *strcasestr(const char *, const char *);
int strcmp(const char *, const char *);
struct tm { int field[9]; long gmtoff; char *zone; };
time_t time(time_t *);
struct tm *localtime_r(const time_t *, struct tm *);
size_t strftime(char *, size_t, const char *, const struct tm *);
struct stat { char before[96]; off_t st_size; char after[40]; };	// 144 bytes, 64 bit inodes
int stat(const char *, struct stat *) __asm__("_stat$INODE64");
int open(const char *, int, ...);
int close(int);
ssize_t write(int, const void *, size_t);
int fsync(int);
int fchmod(int, unsigned short);
int mkstemp(char *);
int mkdir(const char *, unsigned short);
int rename(const char *, const char *);
int unlink(const char *);
pid_t getpid(void);
#define O_WRONLY 0x0001
#define O_APPEND 0x0008
#define O_CREAT 0x0200
struct passwd { char *pw_name, *pw_passwd; uid_t pw_uid; gid_t pw_gid; };
struct group { char *gr_name, *gr_passwd; gid_t gr_gid; char **gr_mem; };
struct passwd *getpwuid(uid_t);
struct group *getgrnam(const char *);
typedef void (*sig_t)(int);
sig_t signal(int, sig_t);
#define SIG_IGN ((sig_t)1)
#define SIGTERM 15
#define EX_OSERR_74 74
int proc_name(int, void *, uint32_t);
uint32_t notify_post(const char *);

// libsystem_trace
kern_return_t _os_trace_set_diagnostic_flags(uint32_t);
const char *_os_trace_prefsdir_path(void);
void os_trace_set_mode(uint32_t);

// libdispatch and blocks
typedef struct dispatch_queue_s *dispatch_queue_t;
typedef struct dispatch_source_s *dispatch_source_t;
extern const struct dispatch_source_type_s _dispatch_source_type_signal;
#define DISPATCH_SOURCE_TYPE_SIGNAL (&_dispatch_source_type_signal)
dispatch_queue_t dispatch_queue_create(const char *, void *);
void dispatch_async(dispatch_queue_t, void (^)(void));
dispatch_source_t dispatch_source_create(const void *, uintptr_t, unsigned long, dispatch_queue_t);
void dispatch_source_set_event_handler(dispatch_source_t, void (^)(void));
void dispatch_activate(void *);
void dispatch_main(void) __attribute__((noreturn));

// XPC
typedef void *xpc_object_t, *xpc_connection_t, *xpc_type_t;
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary, _xpc_type_error, _xpc_type_bool;
extern const struct _xpc_dictionary_s _xpc_error_connection_invalid;
#define XPC_TYPE_CONNECTION ((xpc_type_t)&_xpc_type_connection)
#define XPC_TYPE_DICTIONARY ((xpc_type_t)&_xpc_type_dictionary)
#define XPC_TYPE_ERROR ((xpc_type_t)&_xpc_type_error)
#define XPC_TYPE_BOOL ((xpc_type_t)&_xpc_type_bool)
#define XPC_ERROR_CONNECTION_INVALID ((xpc_object_t)&_xpc_error_connection_invalid)
#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1
xpc_type_t xpc_get_type(xpc_object_t);
xpc_object_t xpc_retain(xpc_object_t);
void xpc_release(xpc_object_t);
char *xpc_copy_description(xpc_object_t);
xpc_connection_t xpc_connection_create_mach_service(const char *, dispatch_queue_t, uint64_t);
void xpc_connection_set_target_queue(xpc_connection_t, dispatch_queue_t);
void xpc_connection_set_event_handler(xpc_connection_t, void (^)(xpc_object_t));
void xpc_connection_activate(xpc_connection_t);
void xpc_connection_cancel(xpc_connection_t);
void xpc_connection_send_message(xpc_connection_t, xpc_object_t);
void xpc_connection_send_barrier(xpc_connection_t, void (^)(void));
void xpc_connection_set_context(xpc_connection_t, void *);
void *xpc_connection_get_context(xpc_connection_t);
pid_t xpc_connection_get_pid(xpc_connection_t);
uid_t xpc_connection_get_euid(xpc_connection_t);
xpc_object_t xpc_connection_copy_entitlement_value(xpc_connection_t, const char *);
int xpc_bool_get_value(xpc_object_t);
xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, size_t);
xpc_object_t xpc_dictionary_create_reply(xpc_object_t);
uint64_t xpc_dictionary_get_uint64(xpc_object_t, const char *);
const void *xpc_dictionary_get_data(xpc_object_t, const char *, size_t *);
void xpc_dictionary_set_uint64(xpc_object_t, const char *, uint64_t);

// CoreFoundation
typedef const void *CFTypeRef, *CFPropertyListRef, *CFAllocatorRef;
typedef const struct __CFString *CFStringRef;
typedef const struct __CFNumber *CFNumberRef;
typedef const struct __CFData *CFDataRef;
typedef const struct __CFArray *CFArrayRef;
typedef struct __CFArray *CFMutableArrayRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef struct __CFDictionary *CFMutableDictionaryRef;
typedef long CFIndex;
typedef unsigned long CFTypeID;
typedef struct { CFIndex location, length; } CFRange;
static inline CFRange CFRangeMake(CFIndex a, CFIndex b) { CFRange r = { a, b }; return r; }
typedef struct { CFIndex version; void *f[5]; } CFDictionaryKeyCallBacks;
typedef struct { CFIndex version; void *f[4]; } CFDictionaryValueCallBacks, CFArrayCallBacks;
extern const CFDictionaryKeyCallBacks kCFTypeDictionaryKeyCallBacks;
extern const CFDictionaryValueCallBacks kCFTypeDictionaryValueCallBacks;
extern const CFArrayCallBacks kCFTypeArrayCallBacks;
#define CFSTR(s) ((CFStringRef)__builtin___CFStringMakeConstantString(s))
#define kCFNumberSInt64Type 4
#define kCFStringEncodingUTF8 0x08000100
#define kCFPropertyListBinaryFormat_v1_0 200
#define kCFPropertyListImmutable 0
CFTypeRef CFRetain(CFTypeRef);
void CFRelease(CFTypeRef);
CFTypeID CFGetTypeID(CFTypeRef);
CFTypeID CFDictionaryGetTypeID(void);
CFTypeID CFNumberGetTypeID(void);
CFTypeID CFStringGetTypeID(void);
CFTypeID CFArrayGetTypeID(void);
CFNumberRef CFNumberCreate(CFAllocatorRef, long, const void *);
unsigned char CFNumberGetValue(CFNumberRef, long, void *);
CFStringRef CFStringCreateWithCString(CFAllocatorRef, const char *, uint32_t);
CFStringRef CFStringCreateWithFormat(CFAllocatorRef, CFDictionaryRef, CFStringRef, ...);
unsigned char CFStringGetCString(CFStringRef, char *, CFIndex, uint32_t);
CFDataRef CFDataCreate(CFAllocatorRef, const void *, CFIndex);
const uint8_t *CFDataGetBytePtr(CFDataRef);
CFIndex CFDataGetLength(CFDataRef);
CFPropertyListRef CFPropertyListCreateWithData(CFAllocatorRef, CFDataRef, unsigned long, void *, void *);
CFDataRef CFPropertyListCreateData(CFAllocatorRef, CFPropertyListRef, long, unsigned long, void *);
CFMutableArrayRef CFArrayCreateMutable(CFAllocatorRef, CFIndex, const CFArrayCallBacks *);
CFMutableArrayRef CFArrayCreateMutableCopy(CFAllocatorRef, CFIndex, CFArrayRef);
CFArrayRef CFArrayCreate(CFAllocatorRef, const void **, CFIndex, const CFArrayCallBacks *);
CFIndex CFArrayGetCount(CFArrayRef);
const void *CFArrayGetValueAtIndex(CFArrayRef, CFIndex);
void CFArrayAppendValue(CFMutableArrayRef, const void *);
void CFArrayAppendArray(CFMutableArrayRef, CFArrayRef, CFRange);
CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef, CFIndex, const CFDictionaryKeyCallBacks *, const CFDictionaryValueCallBacks *);
CFMutableDictionaryRef CFDictionaryCreateMutableCopy(CFAllocatorRef, CFIndex, CFDictionaryRef);
const void *CFDictionaryGetValue(CFDictionaryRef, const void *);
unsigned char CFDictionaryContainsKey(CFDictionaryRef, const void *);
CFIndex CFDictionaryGetCount(CFDictionaryRef);
void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
void CFDictionaryRemoveValue(CFMutableDictionaryRef, const void *);
void CFDictionaryApplyFunction(CFDictionaryRef, void (*)(const void *, const void *, void *), void *);

#define LOG_FILE "/private/var/db/diagnostics/diagnosticd.0.log"
#define LOG_FILE_OLD "/private/var/db/diagnostics/diagnosticd.1.log"
