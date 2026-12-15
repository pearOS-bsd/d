/* The few declarations of libSystem and CoreFoundation that powerd needs (built with clang and ld64.lld, with no header of Apple's, like the other daemons here).  BSD-2-Clause. */
#ifndef PEAR_POWERD_MAC_H
#define PEAR_POWERD_MAC_H
#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 timeout, u32 notify);
extern int vm_allocate(u32 task, u64 *addr, u64 size, int flags);
extern int vm_deallocate(u32 task, u64 addr, u64 size);
extern int mach_port_deallocate(u32 task, u32 name);
extern int notify_register_check(const char *name, int *token);
extern u32 notify_set_state(int token, u64 state);
extern u32 notify_post(const char *name);
extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, unsigned long n);
extern long write(int fd, const void *buf, unsigned long n);
extern int close(int fd);
extern int ioctl(int fd, unsigned long req, ...);
extern int kill(int pid, int sig);
extern int *__error(void);
extern long time(long *t);
extern int snprintf(char *s, unsigned long n, const char *fmt, ...);
extern void *memcpy(void *d, const void *s, unsigned long n);
extern void *memset(void *d, int c, unsigned long n);
extern int memcmp(const void *a, const void *b, unsigned long n);
extern int strncmp(const char *a, const char *b, unsigned long n);
extern unsigned long strlen(const char *s);
extern unsigned long strtoul(const char *s, char **end, int base);
extern char *strchr(const char *s, int c);
extern char *getenv(const char *name);
extern void exit(int);

typedef const void *CFTypeRef;
typedef const struct __CFString *CFStringRef;
typedef struct __CFDictionary *CFMutableDictionaryRef;
typedef struct __CFArray *CFMutableArrayRef;
typedef const struct __CFData *CFDataRef;
typedef long CFIndex;
#define UTF8 0x08000100u
#define kCFNumberIntType 9
extern const void *const kCFBooleanTrue, *const kCFBooleanFalse;
extern const char kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks, kCFTypeArrayCallBacks;
extern CFStringRef CFStringCreateWithCString(const void *a, const char *s, u32 enc);
extern CFTypeRef CFNumberCreate(const void *a, CFIndex type, const void *v);
extern u8 CFNumberGetValue(CFTypeRef n, CFIndex type, void *v);
extern CFMutableDictionaryRef CFDictionaryCreateMutable(const void *a, CFIndex cap, const void *k, const void *v);
extern CFMutableDictionaryRef CFDictionaryCreateMutableCopy(const void *a, CFIndex cap, CFTypeRef d);
extern void CFDictionarySetValue(CFMutableDictionaryRef d, const void *k, const void *v);
extern const void *CFDictionaryGetValue(CFTypeRef d, const void *k);
extern CFMutableArrayRef CFArrayCreateMutable(const void *a, CFIndex cap, const void *cb);
extern void CFArrayAppendValue(CFMutableArrayRef a, const void *v);
extern unsigned long CFGetTypeID(CFTypeRef t);
extern unsigned long CFDictionaryGetTypeID(void);
extern unsigned long CFNumberGetTypeID(void);
extern unsigned long CFStringGetTypeID(void);
extern CFDataRef CFPropertyListCreateData(const void *a, CFTypeRef plist, CFIndex format, unsigned long opt, CFTypeRef *err);
extern CFTypeRef CFPropertyListCreateWithData(const void *a, CFDataRef data, unsigned long opt, CFIndex *format, CFTypeRef *err);
extern CFDataRef CFDataCreate(const void *a, const u8 *bytes, CFIndex len);
extern const u8 *CFDataGetBytePtr(CFDataRef d);
extern CFIndex CFDataGetLength(CFDataRef d);
extern CFTypeRef CFRetain(CFTypeRef t);
extern u8 CFEqual(CFTypeRef a, CFTypeRef b);
extern void CFRelease(CFTypeRef t);
#endif
