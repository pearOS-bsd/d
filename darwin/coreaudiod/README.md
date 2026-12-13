# coreaudiod

The audio daemon of pearOS: it serves `com.apple.audio.audiohald` with the MIG messages of the Mac's `coreaudiod`, so that the **real CoreAudio client** (`CoreAudio.framework` of the user's Mac, in the dyld shared cache) talks to it, and it plays through FreeBSD `sound(4)` (`/dev/dsp`).  The protocol, message by message, is in [`CoreAudio/docs/HAL-PROTOCOL.md`](https://github.com/pearOS-bsd/CoreAudio/blob/main/docs/HAL-PROTOCOL.md).

## What it does
* One output device (the default unit of `/dev/sndstat`), its stream, volume and mute, with the ids and sizes of a Mac (`objects.c`).
* The IO contexts: the shared memory (status page, buffer table, buffers) and the cycle, woken by two semaphores or by messages, whichever `Start` the client uses (`io.c`).
* Volume and mute through `/dev/mixer` (`oss.c`).

Not yet: input, more devices, sample rates other than 48000, device and property change notifications, aggregate devices, taps, settings, `AudioComponentRegistrar` / system sounds, `AudioToolbox`.

## Needs
* darwinator with `thread_policy_get` (the client's IO thread asks for it).
* The launchd of `../launchd` and a job with the two Mach services (`com.apple.audio.coreaudiod.plist`).

## Build
    sh build.sh OUTDIR                      # on FreeBSD (llvm21 ld64.lld), or anywhere: CC=clang LD=ld64.lld sh build.sh OUTDIR
    sh test/build.sh OUTDIR                 # the test client and the two debugging dylibs
`COREAUDIOD_TRACE=1` logs each request; `COREAUDIOD_DSP` and `COREAUDIOD_MIXER` name other devices.

## Test
* `test/objects_test.c`: the property model, on any host.
* `test/run.sh OUTDIR LAUNCHD [SECONDS] [INSERT]`: on a pearOS system, as root: `sine` plays 440 Hz through `AudioDeviceCreateIOProcID` / `AudioDeviceStart`.
* With a QEMU VM that records its card, check the recording with `test/checkwav.py`:

      qemu-system-x86_64 ... -audiodev wav,id=snd0,path=out.wav -device intel-hda -device hda-output,audiodev=snd0
      kldload snd_hda
      sh run.sh OUTDIR /path/to/launchd 3
      python3 checkwav.py out.wav 440        # frequency, purity, gaps of silence

* `INSERT=semaphores.dylib` takes the client's semaphore path (a Mac does: the feature flag `AudioHAL/AMCP_Allow_Client_IO_Timeout_macOS` is on there, and reads as off on the test VM); `oslogtrace.dylib` prints what the client says to `os_log` and every C++ exception it throws (pearOS has no `logd`).
