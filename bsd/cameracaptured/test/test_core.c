/* One test for each row of the "fails closed" table in docs/development/PRIVACY-INDICATOR.md (the core, with fake parts). */
#include "../camcore.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

struct fake { int session, tcc, ind_err, dev_err; char log[256]; int dev, dot; };
static void lg(struct fake *f, const char *s) { strncat(f->log, s, sizeof f->log - strlen(f->log) - 1); }
static int f_session(void *x, int pid) { (void)pid; return ((struct fake *)x)->session; }
static int f_tcc(void *x, int pid) { (void)pid; return ((struct fake *)x)->tcc; }
static int f_ind(void *x, int on) { struct fake *f = x; if (on && f->ind_err) { lg(f, "I?"); return -1; } f->dot = on; lg(f, on ? "I+" : "I-"); return 0; }
static int f_open(void *x) { struct fake *f = x; if (f->dev_err) { lg(f, "D?"); return -1; } f->dev = 1; lg(f, "D+"); return 0; }
static void f_close(void *x) { struct fake *f = x; f->dev = 0; lg(f, "D-"); }

static void setup(struct cam *c, struct fake *f) { memset(f, 0, sizeof *f); f->session = 1; f->tcc = 1; struct cam_ops o = { f, f_session, f_tcc, f_ind, f_open, f_close }; cam_init(c, &o); }

int main(void)
{
	struct cam c; struct fake f;

	/* normal: the indicator is confirmed before the device is opened; on the way out the device closes before the dot goes */
	setup(&c, &f); CHECK(cam_attach(&c, 10) == CAM_OK); CHECK(!strcmp(f.log, "I+D+")); CHECK(f.dev && f.dot);
	CHECK(cam_attach(&c, 11) == CAM_OK); CHECK(!strcmp(f.log, "I+D+"));            /* a second client: nothing changes */
	cam_detach(&c, 10); CHECK(f.dev && f.dot);                                     /* one is left */
	cam_detach(&c, 11); CHECK(!strcmp(f.log, "I+D+D-I-")); CHECK(!f.dev && !f.dot);

	/* WindowServer refuses or does not answer: the device is not opened */
	setup(&c, &f); f.ind_err = 1; CHECK(cam_attach(&c, 10) == CAM_E_INDICATOR); CHECK(!f.dev && !strcmp(f.log, "I?"));

	/* tccd down, "unknown" or no: denied, and neither the dot nor the device */
	setup(&c, &f); f.tcc = 0; CHECK(cam_attach(&c, 10) == CAM_E_DENIED); CHECK(f.log[0] == 0);
	setup(&c, &f); f.tcc = -1; CHECK(cam_attach(&c, 10) == CAM_E_DENIED); CHECK(f.log[0] == 0);

	/* not the console session (or locked): denied before TCC is even asked */
	setup(&c, &f); f.session = 0; f.tcc = 1; CHECK(cam_attach(&c, 10) == CAM_E_SESSION); CHECK(f.log[0] == 0);

	/* a bad pid never gets in */
	setup(&c, &f); CHECK(cam_attach(&c, 0) == CAM_E_DENIED); CHECK(cam_attach(&c, -5) == CAM_E_DENIED); CHECK(f.log[0] == 0);

	/* the device cannot be opened: the dot is withdrawn again, nothing stays on */
	setup(&c, &f); f.dev_err = 1; CHECK(cam_attach(&c, 10) == CAM_E_DEVICE); CHECK(!f.dot && !f.dev && !strcmp(f.log, "I+D?I-"));

	/* WindowServer dies while the camera is open: the device closes first, every client is dropped, nothing is open */
	setup(&c, &f); cam_attach(&c, 10); cam_attach(&c, 11); f.log[0] = 0;
	CHECK(cam_indicator_lost(&c) == 2); CHECK(!strcmp(f.log, "D-")); CHECK(!f.dev && c.n == 0);
	/* ... and it opens again only after a new registration of the indicator */
	f.log[0] = 0; CHECK(cam_attach(&c, 10) == CAM_OK); CHECK(!strcmp(f.log, "I+D+"));
	/* ... and if the window server is still down, it does not */
	cam_indicator_lost(&c); f.ind_err = 1; f.log[0] = 0; CHECK(cam_attach(&c, 10) == CAM_E_INDICATOR); CHECK(!f.dev);

	/* a client that asks again does not get a second slot; the table is bounded */
	setup(&c, &f); cam_attach(&c, 10); cam_attach(&c, 10); CHECK(c.n == 1);
	for (int p = 100; p < 100 + CAM_MAXCLIENTS; p++) cam_attach(&c, p);
	CHECK(c.n == CAM_MAXCLIENTS); CHECK(cam_attach(&c, 9999) == CAM_E_BUSY);

	/* recheck: tccd killed / permission taken away while a session is open: that client loses the camera, the last one closes everything */
	{
		int out[4];
		setup(&c, &f); cam_attach(&c, 10); cam_attach(&c, 11); f.log[0] = 0;
		CHECK(cam_recheck(&c, out, 4) == 0); CHECK(f.log[0] == 0 && c.n == 2);              /* still allowed: nothing happens */
		f.tcc = -1;                                                                         /* tccd gone */
		CHECK(cam_recheck(&c, out, 4) == 2); CHECK(c.n == 0); CHECK(!strcmp(f.log, "D-I-")); CHECK(!f.dev && !f.dot);
		setup(&c, &f); cam_attach(&c, 10); f.session = 0; f.log[0] = 0;                     /* the session went */
		CHECK(cam_recheck(&c, out, 4) == 1 && out[0] == 10); CHECK(!f.dev && !f.dot);
		setup(&c, &f); cam_attach(&c, 10); f.tcc = 0; f.log[0] = 0;                         /* revoked */
		CHECK(cam_recheck(&c, out, 4) == 1); CHECK(!f.dev && !f.dot);
	}

	if (failures) { printf("test_core: %d failures\n", failures); return 1; }
	printf("test_core: all passed\n"); return 0;
}
