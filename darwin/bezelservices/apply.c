/* An NSSystemDefined event of a volume or mute key -> the default output device of CoreAudio, through the properties BezelServices sets: kAudioHardwareServiceDeviceProperty_VirtualMainVolume
 * ('vmvc') and kAudioDevicePropertyMute ('mute'); the feedback sound is the file of its own bundle (from the Mac, macdeps), played as a system sound. */
#include "keys.h"
#include "mac.h"
#include "osd.h"

#define	FIELD_SUBTYPE	0x53	/* the CGEvent fields that carry an NSSystemDefined event's subtype and data1 */
#define	FIELD_DATA1	0x95
#define	SOUND		"/System/Library/LoginPlugins/BezelServices.loginPlugin/Contents/Resources/volume.aiff"

static u32
default_output(void)
{
	AudioObjectPropertyAddress a = { FOURCC('d', 'O', 'u', 't'), FOURCC('g', 'l', 'o', 'b'), 0 };
	u32 dev = 0, size = sizeof(dev);

	return (AudioObjectGetPropertyData(1, &a, 0, 0, &size, &dev) == 0 ? dev : 0);
}

static int
get(u32 dev, u32 selector, void *value)
{
	AudioObjectPropertyAddress a = { selector, FOURCC('o', 'u', 't', 'p'), 0 };
	u32 size = 4;

	return (AudioObjectGetPropertyData(dev, &a, 0, 0, &size, value) == 0);
}

static void
set(u32 dev, u32 selector, const void *value)
{
	AudioObjectPropertyAddress a = { selector, FOURCC('o', 'u', 't', 'p'), 0 };

	(void)AudioObjectSetPropertyData(dev, &a, 0, 0, 4, value);
}

static int
feedback_pref(void)
{
	static CFTypeRef key;
	CFTypeRef v;
	int on = 0;

	if (key == 0)
		key = CFStringCreateWithCString(0, "com.apple.sound.beep.feedback", 0x08000100 /* UTF-8 */);
	(void)CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
	if ((v = CFPreferencesCopyAppValue(key, kCFPreferencesAnyApplication)) == 0)
		return (0);
	if (CFGetTypeID(v) == CFBooleanGetTypeID())
		on = CFBooleanGetValue(v);
	else if (CFGetTypeID(v) == CFNumberGetTypeID())
		(void)CFNumberGetValue(v, 9 /* kCFNumberIntType */, &on);
	CFRelease(v);
	return (on != 0);
}

static void
play_feedback(void)
{
	static u32 sound;
	CFTypeRef url;

	if (sound == 0 && (url = CFURLCreateFromFileSystemRepresentation(0, (const unsigned char *)SOUND, sizeof(SOUND) - 1, 0)) != 0) {
		if (AudioServicesCreateSystemSoundID(url, &sound) != 0)
			sound = 0;
		CFRelease(url);
	}
	if (sound != 0)
		AudioServicesPlaySystemSound(sound);
}

/* The display: what BezelServices calls, +[OSDManager sharedManager] of the Mac's own OSD.framework.  The framework picks the server (com.apple.SystemBanner, ControlCenter; else com.apple.OSDUIHelper)
 * and drops the first request of a new connection, on the Mac as here. */
static void
show_osd(long long image, u32 msec, u32 chiclets)
{
	static void *manager, *(*send)(void *, void *, ...);
	static void *show;
	static int tried;

	if (!tried) {
		void *(*cls)(const char *), *(*sel)(const char *);

		tried = 1;
		if (dlopen("/System/Library/PrivateFrameworks/OSD.framework/OSD", 1 /* RTLD_LAZY */) == 0)
			return;
		cls = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "objc_getClass");
		sel = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "sel_registerName");
		send = (void *(*)(void *, void *, ...))dlsym(RTLD_DEFAULT, "objc_msgSend");
		if (cls == 0 || sel == 0 || send == 0 || cls("OSDManager") == 0)
			return;
		show = sel("showImage:onDisplayID:priority:msecUntilFade:filledChiclets:totalChiclets:locked:");
		manager = send(cls("OSDManager"), sel("sharedManager"));
	}
	if (manager != 0)
		((void (*)(void *, void *, long long, u32, u32, u32, u32, u32, signed char))send)(manager, show, image, CGMainDisplayID(), BS_OSD_PRIORITY, msec, chiclets, BS_OSD_CHICLETS, 0);
}

void
bs_handle_event(CGEventRef event)
{
	static long long image = BS_OSD_VOLUME;	/* of the last press: the release shows it again */
	struct bs_action act;
	u32 dev, muted = 0, was_muted, m;
	float v;

	if (CGEventGetType(event) != 14 /* NX_SYSDEFINED */ || CGEventGetIntegerValueField(event, FIELD_SUBTYPE) != 8 /* NX_SUBTYPE_AUX_CONTROL_BUTTONS */)
		return;
	act = bs_decide(CGEventGetIntegerValueField(event, FIELD_DATA1), CGEventGetFlags(event), feedback_pref());
	if ((dev = default_output()) == 0)
		return;
	(void)get(dev, FOURCC('m', 'u', 't', 'e'), &muted);
	was_muted = muted;
	if (act.step != 0 && get(dev, FOURCC('v', 'm', 'v', 'c'), &v)) {
		v = bs_step_volume(v, act.step, act.fine);
		/* a level above zero unmutes, zero mutes */
		m = v <= 0.0f;
		if (m != muted)
			set(dev, FOURCC('m', 'u', 't', 'e'), &m);
		muted = m;
		set(dev, FOURCC('v', 'm', 'v', 'c'), &v);
	}
	if (act.toggle_mute) {
		m = !muted;
		set(dev, FOURCC('m', 'u', 't', 'e'), &m);
		act.feedback = act.feedback && muted;
		muted = m;
	}
	if (act.show != 0) {
		if (act.show == 1)
			image = bs_osd_image(was_muted != 0, muted != 0);
		v = 0.0f;
		(void)get(dev, FOURCC('v', 'm', 'v', 'c'), &v);
		show_osd(image, act.show == 1 ? BS_OSD_MSEC_DOWN : BS_OSD_MSEC_UP, bs_osd_chiclets(v, muted != 0));
	}
	if (act.feedback)
		play_feedback();
}
