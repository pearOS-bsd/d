/* The property model of coreaudiod, checked on any host: the sizes and values a client depends on, as measured on a Mac (CoreAudio/docs/REAL-HAL-PROPERTIES.md).
 *   cc -o objects_test objects_test.c ../objects.c && ./objects_test */
#include "../objects.h"

extern int printf(const char *fmt, ...);

static float vol = 0.625f;
static int muted;
const char *oss_device_name(void) { return ("Test Speakers"); }
float oss_volume(void) { return (vol); }
void oss_set_volume(float v) { vol = v; }
int oss_mute(void) { return (muted); }
void oss_set_mute(int on) { muted = on; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static int
get(u32 obj, u32 sel, u32 scope, struct value *v)
{
	struct address a = { sel, scope, 0 };

	return (obj_get(obj, a, 0, 0, v));
}

#define GLOB FOURCC('g', 'l', 'o', 'b')
#define OUTP FOURCC('o', 'u', 't', 'p')
#define INPT FOURCC('i', 'n', 'p', 't')

int
main(void)
{
	struct value v;
	struct address a = { FOURCC('v', 'o', 'l', 'm'), OUTP, 0 };
	float half = 0.5f;
	u32 cls, base;

	CHECK(get(OBJ_SYSTEM, FOURCC('c', 'l', 'a', 's'), GLOB, &v) == 0 && *(u32 *)v.data == FOURCC('a', 's', 'y', 's'));
	CHECK(get(OBJ_SYSTEM, FOURCC('d', 'e', 'v', '#'), GLOB, &v) == 0 && v.len == 4);
	CHECK(get(OBJ_SYSTEM, FOURCC('d', 'O', 'u', 't'), GLOB, &v) == 0 && *(u32 *)v.data == OBJ_DEVICE);
	CHECK(get(OBJ_DEVICE, FOURCC('t', 'r', 'a', 'n'), GLOB, &v) == 0 && *(u32 *)v.data == FOURCC('n', 'i', 't', 'l'));
	CHECK(get(OBJ_DEVICE, FOURCC('l', 'n', 'a', 'm'), GLOB, &v) == 0 && v.is_string && v.len == 13);
	CHECK(get(OBJ_DEVICE, FOURCC('s', 't', 'm', '#'), OUTP, &v) == 0 && v.len == 4);
	CHECK(get(OBJ_DEVICE, FOURCC('s', 't', 'm', '#'), INPT, &v) == 0 && v.len == 0);
	CHECK(get(OBJ_DEVICE, FOURCC('n', 's', 'r', 't'), GLOB, &v) == 0 && v.len == 8 && *(double *)v.data == 48000.0);
	CHECK(get(OBJ_DEVICE, FOURCC('v', 'm', 'v', 'c'), OUTP, &v) == 0 && *(float *)v.data == 0.625f);
	CHECK(obj_set(OBJ_DEVICE, a, &half, 4) == 0 && get(OBJ_DEVICE, FOURCC('v', 'o', 'l', 'm'), OUTP, &v) == 0 && *(float *)v.data == 0.5f);
	CHECK(get(OBJ_STREAM, FOURCC('s', 'f', 'm', 't'), GLOB, &v) == 0 && v.len == 40);
	CHECK(get(OBJ_IOCONTEXT, FOURCC('g', 'r', 'i', 'd'), OUTP, &v) == 0 && v.len == 56);
	CHECK(get(OBJ_IOCONTEXT, FOURCC('g', 'r', 'i', 'd'), INPT, &v) == 0 && v.len == 0);
	CHECK(get(0x20, FOURCC('c', 'l', 'a', 's'), GLOB, &v) == FOURCC('!', 'o', 'b', 'j'));
	CHECK(obj_class(OBJ_STREAM, &cls, &base) && cls == FOURCC('a', 's', 't', 'r') && base == FOURCC('a', 'o', 'b', 'j'));
	printf("objects_test: %d failures\n", failures);
	return (failures != 0);
}
