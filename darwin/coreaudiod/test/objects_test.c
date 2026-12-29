/* The property model of coreaudiod, checked on any host: the sizes and values a client depends on, as measured on a Mac (CoreAudio/docs/REAL-HAL-PROPERTIES.md), and what a change announces.
 *   cc -o objects_test objects_test.c ../objects.c && ./objects_test */
#include "../objects.h"
#include "../oss.h"

extern int printf(const char *fmt, ...);

/* the card, the IO contexts and the listeners, faked */
int oss_units(struct oss_unit *u, int max)
{
	(void)max;
	memset(u, 0, 2 * sizeof(*u));
	u[0].unit = 0; u[0].play = 1; u[0].is_default = 1; memcpy(u[0].name, "Test Speakers", 14);
	u[1].unit = 1; u[1].play = 1; u[1].record = 1; memcpy(u[1].name, "Test Headset", 13);
	return (2);
}
static float vol = 0.625f;
static int muted, announced, announced_system;
float oss_volume(int unit, int input) { (void)unit; (void)input; return (vol); }
void oss_set_volume(int unit, int input, float v) { (void)unit; (void)input; vol = v; }
int oss_mute(int unit, int input) { (void)unit; (void)input; return (muted); }
void oss_set_mute(int unit, int input, int on) { (void)unit; (void)input; muted = on; }
void notify(u32 obj, const struct address *a, u32 n) { (void)a; (void)n; announced++; if (obj == OBJ_SYSTEM) announced_system++; }
void notify_one(u32 obj, u32 s, u32 sc) { (void)s; (void)sc; announced++; if (obj == OBJ_SYSTEM) announced_system++; }
int io_device(u32 id) { return (id == OBJ_IOCONTEXT ? 0 : -1); }
u32 io_frames(u32 id) { (void)id; return (512); }
void io_set_frames(u32 id, u32 f) { (void)id; (void)f; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

#define GLOB FOURCC('g', 'l', 'o', 'b')
#define OUTP FOURCC('o', 'u', 't', 'p')
#define INPT FOURCC('i', 'n', 'p', 't')

static struct value v;

static int
get(u32 obj, u32 sel, u32 scope)
{
	struct address a = { sel, scope, 0 };

	return (obj_get(obj, a, 0, 0, &v));
}

static int
set(u32 obj, u32 sel, u32 scope, const void *d, u32 n)
{
	struct address a = { sel, scope, 0 };

	return (obj_set(obj, a, d, n));
}

int
main(void)
{
	u32 cls, base, out, other, mic, f = 64, on = 1;
	float half = 0.5f;
	double r44 = 44100, bad = 12345;
	int before;

	devices_scan(1);
	out = DEVICE_ID(default_output);
	CHECK(get(OBJ_SYSTEM, FOURCC('c', 'l', 'a', 's'), GLOB) == 0 && *(u32 *)v.data == FOURCC('a', 's', 'y', 's'));
	CHECK(get(OBJ_SYSTEM, FOURCC('d', 'e', 'v', '#'), GLOB) == 0 && v.len == 12);	/* two outputs and one input */
	CHECK(get(OBJ_SYSTEM, FOURCC('d', 'O', 'u', 't'), GLOB) == 0 && *(u32 *)v.data == out);
	CHECK(get(OBJ_SYSTEM, FOURCC('d', 'I', 'n', ' '), GLOB) == 0 && *(u32 *)v.data != 0);
	mic = *(u32 *)v.data;
	other = DEVICE_ID(1);
	CHECK(other != out && other != mic);
	CHECK(get(out, FOURCC('t', 'r', 'a', 'n'), GLOB) == 0 && *(u32 *)v.data == FOURCC('p', 'c', 'i', ' '));
	CHECK(get(out, FOURCC('l', 'n', 'a', 'm'), GLOB) == 0 && v.is_string && v.len == 13);
	CHECK(get(out, FOURCC('s', 't', 'm', '#'), OUTP) == 0 && v.len == 4);
	CHECK(get(out, FOURCC('s', 't', 'm', '#'), INPT) == 0 && v.len == 0);
	CHECK(get(mic, FOURCC('s', 't', 'm', '#'), INPT) == 0 && v.len == 4);
	CHECK(get(out, FOURCC('n', 's', 'r', 't'), GLOB) == 0 && v.len == 8 && *(double *)v.data == 48000.0);
	CHECK(get(out, FOURCC('v', 'm', 'v', 'c'), OUTP) == 0 && *(float *)v.data == 0.625f);
	before = announced;
	CHECK(set(out, FOURCC('v', 'o', 'l', 'm'), OUTP, &half, 4) == 0 && vol == 0.5f && announced > before);
	before = announced;
	CHECK(set(out, FOURCC('m', 'u', 't', 'e'), OUTP, &on, 4) == 0 && muted == 1 && announced > before);
	before = announced;
	vol = 0.9f;
	devices_poll();					/* a change by another program is announced */
	CHECK(announced > before);
	CHECK(get(out + PART_STREAM, FOURCC('s', 'f', 'm', 't'), GLOB) == 0 && v.len == 40);
	CHECK(set(out, FOURCC('n', 's', 'r', 't'), GLOB, &r44, 8) == 0 && get(out, FOURCC('n', 's', 'r', 't'), GLOB) == 0 && *(double *)v.data == 44100.0);
	CHECK(set(out, FOURCC('n', 's', 'r', 't'), GLOB, &bad, 8) != 0);
	CHECK(set(out, FOURCC('f', 's', 'i', 'z'), GLOB, &f, 4) == 0 && get(out, FOURCC('f', 's', 'i', 'z'), GLOB) == 0 && *(u32 *)v.data == MIN_FRAMES);
	before = announced_system;
	CHECK(set(OBJ_SYSTEM, FOURCC('d', 'O', 'u', 't'), GLOB, &other, 4) == 0 && default_output == 1 && announced_system > before);
	CHECK(set(OBJ_SYSTEM, FOURCC('d', 'O', 'u', 't'), GLOB, &mic, 4) != 0);	/* not an output */
	/* as a Mac: no names on the system object, 'powh' is there, and an id that names nothing is no object */
	CHECK(get(OBJ_SYSTEM, FOURCC('l', 'n', 'a', 'm'), GLOB) != 0 && get(OBJ_SYSTEM, FOURCC('a', 'm', 's', 't'), GLOB) != 0);
	CHECK(get(OBJ_SYSTEM, FOURCC('p', 'o', 'w', 'h'), GLOB) == 0);
	CHECK(get(9999, FOURCC('c', 'l', 'a', 's'), GLOB) != 0);
	CHECK(get(OBJ_IOCONTEXT, FOURCC('g', 'r', 'i', 'd'), OUTP) == 0 && v.len == 56);
	CHECK(get(OBJ_IOCONTEXT, FOURCC('g', 'r', 'i', 'd'), INPT) == 0 && v.len == 0);
	CHECK(get(0x20, FOURCC('c', 'l', 'a', 's'), GLOB) == FOURCC('!', 'o', 'b', 'j'));
	CHECK(obj_class(out + PART_STREAM, &cls, &base) && cls == FOURCC('a', 's', 't', 'r') && base == FOURCC('a', 'o', 'b', 'j'));
	printf("objects_test: %d failures\n", failures);
	return (failures != 0);
}
