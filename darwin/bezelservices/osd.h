/* What BezelServices shows for the volume and mute keys (macOS 26.7.2: loginwindow's log "Showing metered OSD: graphic duration priority chiclets" while the keys were pressed, and the arguments of
 * -[OSDManager showImage:onDisplayID:priority:msecUntilFade:filledChiclets:totalChiclets:locked:] traced with dtrace).  No system calls here: test/keys_test.c runs it. */
#ifndef BS_OSD_H
#define BS_OSD_H

enum { BS_OSD_BRIGHTNESS = 1 /* continuousBrightness (BrightnessStateMachine displayOSD: 1; 2 when the display's brightness is locked) */, BS_OSD_MUTE_ON = 4, BS_OSD_MUTE_OFF = 5, BS_OSD_VOLUME = 23 };	/* OSDGraphic: the names ControlCenter prints are standardMuteOn, standardMuteOff, standardContinuousVolume */
#define	BS_OSD_PRIORITY		0x1f4
#define	BS_OSD_MSEC_DOWN	4000	/* the press and each repeat */
#define	BS_OSD_MSEC_UP		1000	/* the release */
#define	BS_OSD_CHICLETS		10000

/* the picture after a key press: muted now (also a level of zero) / unmuted by this press / the level */
static inline long long
bs_osd_image(int was_muted, int muted)
{
	return (muted ? BS_OSD_MUTE_ON : was_muted ? BS_OSD_MUTE_OFF : BS_OSD_VOLUME);
}

static inline unsigned int
bs_osd_chiclets(float volume, int muted)
{
	return (muted || volume <= 0.0f ? 0 : volume >= 1.0f ? BS_OSD_CHICLETS : (unsigned int)(volume * BS_OSD_CHICLETS + 0.5f));
}
#endif
