# mediaremoted

The Now Playing server of pearOS: `com.apple.mediaremoted.xpc`, wire compatible with Apple's `mediaremoted` of macOS 26.7.2.  Apple's own `MediaRemote.framework` (`MRMediaRemoteGetNowPlayingInfo`, `MRMediaRemoteSendCommand`, `MPNowPlayingInfoCenter`, Control Center's Now Playing tile) talks to it unchanged.  Plain C, no Apple header (`../common/build-objc.sh`).

Evidence and the message table: `docs/development/MEDIAREMOTE-OBSERVED.md` and `MEDIAREMOTE-WIRE.md` (docs repo).  Everything here was read from Apple's daemon on the Mac VM with `test/observe/xi.c` (an interposer that logs the XPC dictionaries of MediaRemote's connections).

## What it does (observed, implemented)

| id (`MRXPC_MESSAGE_ID_KEY`) | meaning | answer |
|---|---|---|
| `0x0200000000000018` | the active player's path | `{PLAYER_PATH_DATA}`: origin alone while nobody plays, else origin + client + player |
| `0x0200000000000024` | a player registers `{path}` | `{ERROR_CODE 0}`, then notifications ApplicationDidRegister, PlayerDidRegister, ActivePlayerDidChange |
| `0x0200000000000032` | supported commands `{path, COMMAND_INFO_ARRAY}` | `{ERROR_CODE 0}`, SupportedCommandsDidChange |
| `0x0200000000000039` | can be now playing (one way, no reply) | PlayerDidRegisterCanBeNowPlaying, ApplicationDidRegisterCanBeNowPlaying |
| `0x0200000000000008` | the playback queue `{path, QUEUE}` | `{ERROR_CODE 0}`, PlaybackQueueChanged |
| `0x0200000000000013` | the playback state `{path, TIMESTAMP, PLAYBACK_STATE}` | `{ERROR_CODE 0}`, PlaybackStateDidChange, IsPlayingDidChange, OriginNowPlayingApplicationDidChange, ActivePlayerPathsDidChange |
| `0x0200000000000012` | the playback state of the active player | `{ERROR_CODE 0, PLAYBACK_STATE}` |
| `0x0200000000000007` | the queue of the active player `{path, QUEUE_REQUEST}` | asked from the player's own connection (event `0x0700000000000002`), its `{QUEUE}` relayed back |
| `0x0400000000000001` | send a command `{path, COMMAND, COMMAND_OPTIONS}` | event `0x0800000000000001` to the player, its `{COMMAND_RESULT_DATA}` relayed back |
| anything else | | the connection is cancelled (what Apple's daemon does to an id it does not know) |

Notifications are events `{MESSAGE_ID 0x0700000000000001, NOTIFICATION_NAME, NOTIFICATION_USERINFO_DATA (binary plist)}` pushed to every connection.  The origin is `{2 "Mac", 3 'LOCL', 5 1}` (this Mac).

## What is not done (fraction: the 10 of the 133 known message ids that a player and a Now Playing reader use)

* The other 123 ids (AirPlay endpoints, routes, volume, Cayenne, call/agent, artwork, audio amplitude, lyrics, ...): answered by cancelling the connection.
* No entitlement checks (`com.apple.mediaremote.full-now-playing-read-access`, `send-commands`): pearOS has no code-signing entitlements, every caller is trusted.  Apple's daemon answers `ERROR_CODE 3` to a caller without them.
* The client identifier: Apple's daemon rewrites it to the code-signing identifier (`pub-<cdhash>`, or `FallbackIdentifier-<pid>` for an unsigned process); here a bundle identifier (a string with a dot) is kept and anything else becomes `FallbackIdentifier-<pid>`.
* One player per `{connection, player}`, up to 32; the active one is the last that played or registered.  No elected-player logic, no "last playing" timeout, no queue cache: the queue is always asked from the player.
* Against Apple's daemon a synthetic reader gets an empty queue (4 bytes `52 00 5a 00`) and the player is not asked: the exact condition under which Apple asks the player is not known.

## Test

* `test/mrd_test.c`: replays the observed exchange (a player process and a reader process) as raw XPC against a daemon at SERVICE: `mrd_test SERVICE`.  Needs a Mac (`clang -fblocks`).  CI: `.github/workflows/mediaremoted.yml` (macOS runner, a launchd agent).
* On the Mac VM: Apple's unmodified `MediaRemote` against ours (job `com.pearos.t.mrd`, Apple's job booted out): `test/observe/pub.m` (publishes Now Playing through `MPNowPlayingInfoCenter`) and `test/observe/cl.m` (`MRMediaRemoteGetNowPlayingInfo`, command 2 = toggle) with `xi.c` loaded; `norm.py` compares the two traces.  Result 2026-12-16: the reader (`cl`) saw the same 10 distinct messages and replies with Apple's daemon and with ours (0 differences), `MRMediaRemoteGetNowPlayingInfo` returned the title, artist, album, duration, elapsed time and rate of the publisher, and the command reached it (`TOGGLE`); the publisher saw the same 11 notifications in the same order; the only differences are lengths that hold a pid or an identifier and queue requests that ControlCenter made to Apple's daemon (its connection had been made to the daemon that was booted out).

Build: `sh build.sh OUTDIR` (llvm with ld64.lld).  Job: `launchd/com.apple.mediaremoted.plist`.  `mediaremoted [-v] [name=NAME]`.
