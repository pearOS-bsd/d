/* The declarations of the public HAL API that the test clients need (they are built with no header of Apple's).  BSD-2-Clause. */
#ifndef PEAR_TEST_HAL_H
#define PEAR_TEST_HAL_H
typedef unsigned int u32;
typedef int OSStatus;
typedef struct { u32 selector, scope, element; } Address;
typedef struct { u32 channels, bytes; void *data; } Buffer;
typedef struct { u32 count; Buffer buffers[1]; } BufferList;
typedef struct { double sample; unsigned long host; double scalar; unsigned long word; unsigned char smpte[24]; u32 flags, reserved; } TimeStamp;
typedef OSStatus (*IOProc)(u32, const TimeStamp *, const BufferList *, const TimeStamp *, BufferList *, const TimeStamp *, void *);
typedef OSStatus (*Listener)(u32, u32, const Address *, void *);

extern OSStatus AudioObjectGetPropertyData(u32 obj, const Address *a, u32 qsize, const void *qual, u32 *size, void *data);
extern OSStatus AudioObjectSetPropertyData(u32 obj, const Address *a, u32 qsize, const void *qual, u32 size, const void *data);
extern OSStatus AudioObjectIsPropertySettable(u32 obj, const Address *a, unsigned char *settable);
extern unsigned char AudioObjectHasProperty(u32 obj, const Address *a);
extern OSStatus AudioObjectAddPropertyListener(u32 obj, const Address *a, Listener proc, void *ctx);
extern OSStatus AudioDeviceCreateIOProcID(u32 dev, IOProc proc, void *ctx, IOProc *id);
extern OSStatus AudioDeviceStart(u32 dev, IOProc id);
extern OSStatus AudioDeviceStop(u32 dev, IOProc id);
extern OSStatus AudioDeviceDestroyIOProcID(u32 dev, IOProc id);
extern int snprintf(char *s, unsigned long n, const char *fmt, ...);
extern long write(int fd, const void *buf, unsigned long n);
extern int usleep(u32 us);
extern int atoi(const char *s);
extern int strcmp(const char *a, const char *b);
extern double sin(double x);

#define F(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))
#define SAY(...) do { char b_[512]; int n_ = snprintf(b_, sizeof(b_), __VA_ARGS__); write(1, b_, n_); } while (0)
#define SYSTEM 1
#define GLOB F('g', 'l', 'o', 'b')
#define OUTP F('o', 'u', 't', 'p')
#define INPT F('i', 'n', 'p', 't')

static OSStatus
get(u32 obj, u32 sel, u32 scope, void *data, u32 size)
{
	Address a = { sel, scope, 0 };

	return (AudioObjectGetPropertyData(obj, &a, 0, 0, &size, data));
}

static __attribute__((unused)) OSStatus
set(u32 obj, u32 sel, u32 scope, const void *data, u32 size)
{
	Address a = { sel, scope, 0 };

	return (AudioObjectSetPropertyData(obj, &a, 0, 0, size, data));
}

static __attribute__((unused)) const char *
four(u32 v, char *s)
{
	s[0] = v >> 24; s[1] = v >> 16; s[2] = v >> 8; s[3] = v; s[4] = 0;
	return (s);
}
#endif
