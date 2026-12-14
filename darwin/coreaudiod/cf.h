/* The few declarations of CoreFoundation that coreaudiod needs: the description of an IO context is a property list.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_CF_H
#define PEAR_COREAUDIOD_CF_H
typedef const void *CFTypeRef, *CFDataRef, *CFStringRef, *CFDictionaryRef, *CFNumberRef, *CFAllocatorRef;
typedef unsigned long CFTypeID;
#define kCFStringEncodingUTF8 0x08000100u

extern CFDataRef CFDataCreate(CFAllocatorRef a, const unsigned char *bytes, long len);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef a, CFDataRef data, unsigned long options, long *format, CFTypeRef *error);
extern CFTypeID CFGetTypeID(CFTypeRef t);
extern CFTypeID CFDictionaryGetTypeID(void);
extern CFTypeID CFNumberGetTypeID(void);
extern CFTypeID CFStringGetTypeID(void);
extern CFTypeRef CFDictionaryGetValue(CFDictionaryRef d, const void *key);
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef a, const char *s, unsigned int encoding);
extern unsigned char CFStringGetCString(CFStringRef s, char *buf, long size, unsigned int encoding);
extern unsigned char CFNumberGetValue(CFNumberRef n, long type, void *value);
extern void CFRelease(CFTypeRef t);
#endif
