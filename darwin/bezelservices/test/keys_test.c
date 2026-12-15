/* cc -o keys_test keys_test.c && ./keys_test */
#include <stdio.h>
#include "../keys.h"
#include "../osd.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)
#define D1(key, state, rep) ((long long)(key) << 16 | (state) << 8 | (rep))

int
main(void)
{
	struct bs_action a;
	float v;
	int i;

	a = bs_decide(D1(0, 0x0a, 0), 0x100, 1); CHECK(a.step == 1 && !a.fine && !a.feedback && !a.toggle_mute);
	a = bs_decide(D1(1, 0x0a, 1), 0, 1); CHECK(a.step == -1 && !a.feedback);			/* a repeat moves too, silently */
	a = bs_decide(D1(0, 0x0b, 0), 0, 1); CHECK(a.step == 0 && a.feedback);				/* the sound at the release */
	a = bs_decide(D1(0, 0x0b, 0), 0, 0); CHECK(!a.feedback);
	a = bs_decide(D1(0, 0x0b, 0), BS_SHIFT, 0); CHECK(a.feedback);					/* Shift inverts the default */
	a = bs_decide(D1(0, 0x0b, 0), BS_SHIFT, 1); CHECK(!a.feedback);
	a = bs_decide(D1(0, 0x0a, 0), BS_SHIFT | BS_OPTION, 0); CHECK(a.step == 1 && a.fine);
	a = bs_decide(D1(0, 0x0a, 0), BS_OPTION, 0); CHECK(a.settings && a.step == 0);
	a = bs_decide(D1(7, 0x0a, 0), 0, 1); CHECK(a.toggle_mute && a.feedback);
	a = bs_decide(D1(7, 0x0a, 1), 0, 1); CHECK(!a.toggle_mute);
	a = bs_decide(D1(7, 0x0b, 0), 0, 1); CHECK(!a.toggle_mute && !a.feedback);
	a = bs_decide(D1(16 /* play */, 0x0a, 0), 0, 1); CHECK(a.step == 0 && !a.toggle_mute);

	CHECK(bs_step_volume(0.40f, 1, 0) == 0.4375f && bs_step_volume(0.40f, -1, 0) == 0.375f);	/* onto the grid of sixteenths */
	CHECK(bs_step_volume(0.375f, 1, 0) == 0.4375f && bs_step_volume(1.0f, 1, 0) == 1.0f && bs_step_volume(0.0f, -1, 0) == 0.0f);
	CHECK(bs_step_volume(0.5f, 1, 1) == 0.515625f && bs_step_volume(0.5f, -1, 1) == 0.484375f);
	/* a mixer that keeps whole percents: the level still reaches both ends */
	for (v = 0.0f, i = 0; i < 16; i++) v = (float)(int)(bs_step_volume(v, 1, 0) * 100.0f + 0.5f) / 100.0f;
	CHECK(v == 1.0f);
	for (i = 0; i < 16; i++) v = (float)(int)(bs_step_volume(v, -1, 0) * 100.0f + 0.5f) / 100.0f;
	CHECK(v == 0.0f);
	for (v = 0.0f, i = 0; i < 64; i++) v = (float)(int)(bs_step_volume(v, 1, 1) * 100.0f + 0.5f) / 100.0f;
	CHECK(v == 1.0f);
	for (i = 0; i < 64; i++) v = (float)(int)(bs_step_volume(v, -1, 1) * 100.0f + 0.5f) / 100.0f;
	CHECK(v == 0.0f);

	/* the on-screen display: what loginwindow's log showed on the Mac */
	a = bs_decide(D1(0, 0x0a, 0), 0, 1); CHECK(a.show == 1);
	a = bs_decide(D1(0, 0x0a, 1), 0, 1); CHECK(a.show == 1);
	a = bs_decide(D1(7, 0x0b, 0), 0, 1); CHECK(a.show == 2);
	a = bs_decide(D1(0, 0x0a, 0), BS_OPTION, 0); CHECK(a.show == 0);
	CHECK(bs_osd_image(0, 0) == 23 && bs_osd_image(0, 1) == 4 && bs_osd_image(1, 0) == 5 && bs_osd_image(1, 1) == 4);
	CHECK(bs_osd_chiclets(0.9375f, 0) == 9375 && bs_osd_chiclets(0.5f, 1) == 0 && bs_osd_chiclets(1.0f, 0) == 10000 && bs_osd_chiclets(0.0625f, 0) == 625);

	/* brightness keys (BezelServices BrightnessStateMachine): the volume's steps, no sound, no mute, the picture is 1 */
	a = bs_decide(D1(2, 0x0a, 0), 0, 1); CHECK(a.display && a.step == 1 && !a.fine && !a.feedback && !a.toggle_mute && a.show == 1);
	a = bs_decide(D1(3, 0x0a, 1), 0, 1); CHECK(a.display && a.step == -1 && a.show == 1);
	a = bs_decide(D1(3, 0x0a, 0), BS_SHIFT | BS_OPTION, 1); CHECK(a.display && a.step == -1 && a.fine);
	a = bs_decide(D1(2, 0x0b, 0), 0, 1); CHECK(a.display && a.step == 0 && !a.feedback && a.show == 2);
	a = bs_decide(D1(2, 0x0a, 0), BS_OPTION, 1); CHECK(!a.display && a.step == 0 && a.show == 0);
	a = bs_decide(D1(0, 0x0a, 0), 0, 1); CHECK(!a.display);
	CHECK(BS_OSD_BRIGHTNESS == 1);

	printf("keys: %d failures\n", failures);
	return (failures != 0);
}
