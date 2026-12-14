/* The HAL object model of coreaudiod: the system object, the devices of sound(4) with their streams and controls, the IO contexts.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_OBJECTS_H
#define PEAR_COREAUDIOD_OBJECTS_H
#include "mach.h"

/* object ids: the system object, then eight ids for each device (the device, its stream, its volume and mute controls), then the IO contexts */
enum { OBJ_SYSTEM = 1, OBJ_DEVICES = 0x30, DEVICE_IDS = 8, MAX_DEVICES = 16, OBJ_IOCONTEXT = 0x100 };
enum { PART_DEVICE, PART_STREAM, PART_VOLUME, PART_MUTE };

#define CHANNELS 2
#define MIN_FRAMES 128		/* the range of the IO buffer of a client ('fsz#') */
#define MAX_FRAMES 4096
#define DEFAULT_FRAMES 512

struct device {
	int used;
	int unit;		/* pcmN */
	int input;		/* a capture device */
	u32 rate;		/* the nominal sample rate */
	u32 frames;		/* the IO buffer size a new context gets */
	int running;		/* a client does IO on it */
	float volume;		/* the last values read from the mixer (to tell when they change) */
	int mute;
	char name[128], uid[64];
};

extern struct device devices[MAX_DEVICES];
extern int default_output, default_input, default_system;	/* indices into devices, -1: none */

#define DEVICE_ID(i) ((u32)(OBJ_DEVICES + (i) * DEVICE_IDS))

/* A property value: plain bytes (numbers, arrays, structures) or a string (the data is ASCII; the wire form is chosen by the routine that asked). */
struct value {
	int is_string;
	u32 len;
	u8 data[2048];
};

struct address { u32 selector, scope, element; };

void devices_scan(int first);	/* read /dev/sndstat: new and gone devices are announced (unless `first`) */
void devices_poll(void);		/* the mixer: changes made by others are announced */
struct device *device_of(u32 obj, int *part);
int obj_class(u32 obj, u32 *cls, u32 *base);		/* 0: no such object */
int obj_get(u32 obj, struct address a, const void *qual, u32 qlen, struct value *v);	/* 0 or an OSStatus */
int obj_settable(u32 obj, struct address a);
int obj_set(u32 obj, struct address a, const void *data, u32 len);	/* makes the change and announces it */
void device_set_running(int i, int running);
#endif
