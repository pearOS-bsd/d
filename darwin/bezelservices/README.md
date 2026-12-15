# bezelservices: the volume and mute keys

On a Mac the volume keys are handled by `/System/Library/LoginPlugins/BezelServices.loginPlugin`, a plug-in of
`loginwindow`. pearOS's `loginwindow` is the login and lock screen only, so the same work is done by this LaunchAgent.

```
evdev KEY_VOLUMEUP/DOWN/MUTE -> WindowServer: NSSystemDefined subtype 8 (no key event, as on the Mac)
  -> listen-only event tap (wsbridge) -> bezelservices -> CoreAudio 'vmvc' / 'mute' on the default output -> coreaudiod -> mixer
```

## What BezelServices does (read from the binary of macOS 26.7)

`VolumeStateMachine handleKeyEvent:shift:control:option:command:` switches on `data1` (key << 16 | 0x0a down / 0x0b up << 8 | repeat);
`changeVolumeBy:type:` computes the level; `AppleSoundSettings` sets the virtual main volume.

| keys | effect |
|---|---|
| volume up / down (press and each repeat) | the level, rounded to 1/64, moves to the next sixteenth |
| Shift-Option + volume | the same in steps of 1/64 |
| volume to a level above zero / to zero | unmutes / mutes |
| mute | toggles mute |
| release of a volume key, unmuting | `volume.aiff` of the plug-in's bundle, when the global default `com.apple.sound.beep.feedback` is on; Shift inverts it |
| Option + volume or mute | opens the Sound settings |
| press, repeat, release of volume or mute | the on-screen display (below) |

The display is `-[OSDManager showImage:onDisplayID:priority:msecUntilFade:filledChiclets:totalChiclets:locked:]` of `OSD.framework`:
image 23 (volume), 4 (muted, also a level of zero), 5 (the press that unmutes), priority 500, 4000 ms on a press or repeat and
1000 ms on the release, chiclets = level x 10000 of 10000.  On macOS 26 the framework sends it to ControlCenter
(`com.apple.SystemBanner`), which draws it (pearOS: `apps/controlcenter-cocoa/CCBanner.m`; `docs/development/VOLUME-HUD.md`).

Registration differs: BezelServices reserves symbolic hot keys (`CGSSetSymbolicHotKeyWithExclusion`); WindowServer does not
deliver hot keys yet, so the agent uses an event tap for `NSSystemDefined`, which sees the same events.

`volume.aiff` is Apple's file: it comes from the user's Mac (macdeps), never from a repository.

## Brightness keys

Keys 2 and 3 (`NX_KEYTYPE_BRIGHTNESS_UP / DOWN`) use the volume's steps (BezelServices `changeBrightnessBy:type:`: sixteenths, Shift-Option 64ths) and show graphic 1 (`continuousBrightness`) through the same OSD call.  Backend: Apple's DisplayServices on a Mac, the ACPI video sysctl `hw.acpi.video.lcd0.brightness` on pearOS (no backlight: the key does nothing); `BS_BRIGHTNESS_FILE` replaces the sysctl in tests (`bsreplay bright-up-down`).  Not done: Option + brightness, the stepwise animation.  Details: `docs/development/CONTROLCENTER-REPLACEMENT.md`.

## Not done

Option + key opening the Sound settings, the repeated beeps at full volume, the media keys, and "Play feedback when volume is changed" in a settings window.

## Test

- `test/keys_test.c`: the key and step logic, on any machine (CI).
- `test/replay.c` (`bsreplay`, built by `build.sh`): records as WindowServer writes them (`test/records.h`), decoded by
  Apple's `CGEventCreateFromData` and applied through CoreAudio. Needs coreaudiod, no window server.
- End to end on the audio VM (2026-12-14): `WindowServer -t` with `wsbridge`, `lsd-stub`, `coreaudiod` and this agent;
  `wskey 72 73 74` moved the FreeBSD mixer 0.50, 0.56, 0.63, 0.56, mute on, mute off, and Shift-Option up gave 0.58.
  Not tried: a physical keyboard (evdev), a real desktop session, the display of a Mac beside it.
