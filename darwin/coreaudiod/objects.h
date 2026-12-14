/* The HAL object model of coreaudiod: what a property of an object is.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_OBJECTS_H
#define PEAR_COREAUDIOD_OBJECTS_H
#include "mach.h"

enum { OBJ_SYSTEM = 1, OBJ_DEVICE = 0x30, OBJ_STREAM = 0x31, OBJ_VOLUME = 0x32, OBJ_MUTE = 0x33, OBJ_IOCONTEXT = 0x100 };

#define RATE 48000
#define CHANNELS 2
#define BUFFER_FRAMES 512

/* A property value: plain bytes (numbers, arrays, structures) or a string (the data is ASCII; the wire form is chosen by the routine that asked). */
struct value {
	int is_string;
	u32 len;
	u8 data[2048];
};

struct address { u32 selector, scope, element; };

int obj_class(u32 obj, u32 *cls, u32 *base);		/* 0: no such object */
int obj_get(u32 obj, struct address a, const void *qual, u32 qlen, struct value *v);	/* 0 or an OSStatus */
int obj_settable(u32 obj, struct address a);
int obj_set(u32 obj, struct address a, const void *data, u32 len);
#endif
