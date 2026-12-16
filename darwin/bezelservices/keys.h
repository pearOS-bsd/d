/* What the volume and mute keys do, from Apple's /System/Library/LoginPlugins/BezelServices.loginPlugin (macOS 26.7: VolumeStateMachine handleKeyEvent:shift:control:option:command:,
 * changeVolumeBy:type: and the state machine's outputs; notes in README.md).  No system calls here: test/keys_test.c runs it on any machine. */
#ifndef BS_KEYS_H
#define BS_KEYS_H

/* data1 of an NSSystemDefined event of subtype 8: key << 16 | state << 8 | repeat (IOKit hidsystem/ev_keymap.h) */
enum { BS_KEY_SOUND_UP = 0, BS_KEY_SOUND_DOWN = 1, BS_KEY_BRIGHTNESS_UP = 2, BS_KEY_BRIGHTNESS_DOWN = 3, BS_KEY_MUTE = 7 };
enum { BS_STATE_DOWN = 0x0a, BS_STATE_UP = 0x0b };
#define	BS_SHIFT	0x20000ull	/* kCGEventFlagMask* */
#define	BS_CONTROL	0x40000ull
#define	BS_OPTION	0x80000ull
#define	BS_COMMAND	0x100000ull

struct bs_action {
	int	step;		/* +1 louder, -1 quieter, 0 */
	int	display;	/* the step is for the display's brightness (BrightnessStateMachine changeBrightnessBy:type:, the same grid of sixteenths / 64ths), not the volume */
	int	fine;		/* Shift-Option: steps of 1/64, not 1/16 */
	int	toggle_mute;
	int	feedback;	/* play volume.aiff (after a toggle: only when it unmuted) */
	int	settings;	/* Option alone: the Sound settings */
	int	show;		/* the on-screen display: 1 the press (or a repeat), 2 the release, 0 none */
};

/* feedback_pref: the global default com.apple.sound.beep.feedback; Shift alone inverts it */
static inline struct bs_action
bs_decide(long long data1, unsigned long long flags, int feedback_pref)
{
	struct bs_action a = { 0, 0, 0, 0, 0, 0, 0 };
	int key = (int)(data1 >> 16), state = (int)(data1 >> 8) & 0xff, repeat = (int)data1 & 1;
	int shift = (flags & BS_SHIFT) != 0, control = (flags & BS_CONTROL) != 0, option = (flags & BS_OPTION) != 0, command = (flags & BS_COMMAND) != 0;
	int feedback = (feedback_pref != 0) != (shift && !control && !option && !command);

	if (key == BS_KEY_BRIGHTNESS_UP || key == BS_KEY_BRIGHTNESS_DOWN) {
		/* no sound, no mute; Option alone is not decoded yet (it opens a settings pane on the Mac) */
		if (option && !shift && !control && !command)
			return (a);
		a.display = 1;
		a.show = state == BS_STATE_DOWN ? 1 : state == BS_STATE_UP ? 2 : 0;
		if (state == BS_STATE_DOWN) {
			a.step = key == BS_KEY_BRIGHTNESS_UP ? 1 : -1;
			a.fine = shift && option && !control && !command;
		}
		return (a);
	}
	if (key != BS_KEY_SOUND_UP && key != BS_KEY_SOUND_DOWN && key != BS_KEY_MUTE)
		return (a);
	if (option && !shift && !control && !command) {
		a.settings = state == BS_STATE_DOWN && !repeat;
		return (a);
	}
	a.show = state == BS_STATE_DOWN ? 1 : state == BS_STATE_UP ? 2 : 0;
	if (key == BS_KEY_MUTE) {
		a.toggle_mute = state == BS_STATE_DOWN && !repeat;
		a.feedback = a.toggle_mute && feedback;
	} else if (state == BS_STATE_DOWN) {		/* the press and each repeat */
		a.step = key == BS_KEY_SOUND_UP ? 1 : -1;
		a.fine = shift && option && !control && !command;
	} else if (state == BS_STATE_UP)
		a.feedback = feedback;			/* once, when the key is released */
	return (a);
}

/* the level is first rounded to 1/64 (with 1/128 of tolerance), then moved to the next mark of the step's grid */
static inline float
bs_step_volume(float v, int step, int fine)
{
	float n = fine ? 64.0f : 16.0f, q = (float)(int)((v + 0.0078125f) * 64.0f) / 64.0f, x;
	int i;

	if (step > 0 && q < 1.0f)
		q = (float)(int)((q + 1.0f / n) * n) / n;
	else if (step < 0 && q > 0.0f) {
		x = (q - 1.0f / n) * n;
		i = (int)x;
		q = (float)(x > (float)i ? i + 1 : i) / n;
	}
	return (q > 1.0f ? 1.0f : q < 0.0f ? 0.0f : q);
}
#endif
