# coreaudiod

The audio daemon of pearOS: it serves `com.apple.audio.audiohald` with the MIG messages of the Mac's `coreaudiod`, so that the **real CoreAudio client** (`CoreAudio.framework` of the user's Mac, in the dyld shared cache) talks to it, and it plays through FreeBSD `sound(4)` (`/dev/dsp`).  The protocol, message by message, is in [`CoreAudio/docs/HAL-PROTOCOL.md`](https://github.com/pearOS-bsd/CoreAudio/blob/main/docs/HAL-PROTOCOL.md).

## What it does
* Devices: every card of `sound(4)` is an output device and, when it records, an input device (`/dev/sndstat`, rescanned: a plugged USB card appears); the default ones can be changed by a client.  Ids, classes and sizes as a Mac answers (`objects.c`).
* The same answers to the cache's client and to our framework ([`CoreAudio`](https://github.com/pearOS-bsd/CoreAudio), `tests/pearos/run.sh`), and as a Mac's daemon where that test found a difference (2026-12-29: no names on the system object, `'powh'`, no object for an id that names nothing, `'who?'` for setting an unknown property, `'duck'`, volume and mute on the device's own side only).  The test kernel needs a `darwinator` with `io_service_add_notification`: without it the cache's client dies at its first IO.
* Volume and mute of each through its mixer (`oss.c`), with the listeners told (the Mac's message 1010500, `notify.c`), also when another program (`mixer(8)`, the Control Center of today) changes them.
* The IO contexts: the shared memory (status page, buffer table, buffers) and the cycle, woken by two semaphores or by messages, whichever `Start` the client uses; playing and recording; 44.1, 48, 88.2, 96 kHz; client buffers of 128 to 4096 frames (`io.c`).
* One real-time engine thread per device that does IO: it wakes the clients, mixes their buffers (a ring per client) and lets the card's queue set the pace.

With the Mac's programs from the cache disk as launchd jobs (`launchd/`, files brought by `macdeps/system-resources.sh`): `AudioComponentRegistrar` (needed by `AudioQueue`, `AVAudioPlayer`, `afplay`) and `systemsoundserverd` (`AudioServicesPlaySystemSound`).

## Known limits
* The Mac's frameworks choose their vector code by `sysctlbyname("hw.optional.*")`: darwinator must answer (it does since 2026-12-14).  Without it every file whose rate is not the device's aborted the player (`AUMultiChannelMixer3.cpp: outputFrames == nFrames`, Apple's scalar resampler, which no Intel Mac runs); this was first seen with mono files and taken for a spatial-mixer problem.
* Volume keys: `darwin/bezelservices` (no on-screen display yet).  Recording asks TCC (`mic.c`: the client records silence until the user allows it in the alert of tccd); no `NSSound`/`NSBeep` in our AppKit, no aggregate devices or taps, the rate change does not pause running clients.

## Needs
* darwinator with `thread_policy_get` (the client's IO thread asks for it) and the real-time `thread_policy_set`.
* For AudioToolbox: the audio components' `Info.plist` files and the two programs above, from the owner's Mac.
* The launchd of `../launchd` and the job `launchd/com.apple.audio.coreaudiod.plist` (two Mach services, user `_coreaudiod`, started on demand); the binary is `/usr/sbin/coreaudiod`.  The image build (`iso/build.sh`) installs both.

## Build
    sh build.sh OUTDIR                      # on FreeBSD (llvm21 ld64.lld), or anywhere: CC=clang LD=ld64.lld sh build.sh OUTDIR
    sh test/build.sh OUTDIR                 # the test client and the two debugging dylibs
`COREAUDIOD_TRACE=1` logs each request; `COREAUDIOD_DSP` and `COREAUDIOD_MIXER` name other devices.

## Test
* `test/objects_test.c`: the property model, on any host.
* Test clients (real CoreAudio API of the cache): `sine` (tone; rate and buffer size as arguments), `props` (devices, default, volume, mute, listeners), `record` (input), `syssound` (system sound), `avplay` (AVAudioPlayer); `afplay` of the Mac works too.
* `test/run.sh OUTDIR LAUNCHD [SECONDS] [INSERT]`: on a pearOS system, as root: `sine` plays 440 Hz through `AudioDeviceCreateIOProcID` / `AudioDeviceStart`.
* With a QEMU VM that records its card, check the recording with `test/checkwav.py`:

      qemu-system-x86_64 ... -audiodev wav,id=snd0,path=out.wav -device intel-hda -device hda-output,audiodev=snd0
      kldload snd_hda
      sh run.sh OUTDIR /path/to/launchd 3
      python3 checkwav.py out.wav 440        # frequency, purity, gaps of silence
      TONES="440 660" sh run.sh OUTDIR /path/to/launchd 8 && python3 checkwav.py out.wav 440,660    # two clients, mixed

* `INSERT=semaphores.dylib` takes the client's semaphore path (a Mac does: the feature flag `AudioHAL/AMCP_Allow_Client_IO_Timeout_macOS` is on there, and reads as off on the test VM); `oslogtrace.dylib` prints what the client says to `os_log` and every C++ exception it throws (pearOS has no `logd`).

Recording permission, tried in a VM 2026-12-24: put `record.c` in an application bundle with `NSMicrophoneUsageDescription` (TCC asks only for those) and give the daemon a tone as its microphone with `COREAUDIOD_DSP_IN=FILE` (raw 16-bit stereo 48 kHz). The first run records silence and shows the alert of tccd; after Don't Allow it stays silent, after Allow `record 3 440` hears the 440 Hz tone and exits 0.  Not compared with a Mac (its test VM showed no windows that day).
