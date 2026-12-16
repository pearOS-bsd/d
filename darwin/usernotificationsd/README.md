# usernotificationsd

The server of `com.apple.usernotifications.listener` for pearOS: what Apple's `UserNotifications.framework` (`UNUserNotificationCenter`) talks to.
NSXPC, Objective-C with no SDK (`../common/objc-min.h`), Foundation of the Mac at run time.  Evidence: `docs/development/USERNOTED-OBSERVED.md`
and `mediaremote-traces/apple-usernotifications-listener.log` (docs repo), read from Apple's usernoted on macOS 26.7.2.

## What is served (same as Apple's)

| selector | what it does here |
|---|---|
| `setObservingUserNotifications:forBundleIdentifier:` | remembers that the application takes `willPresent` calls |
| `requestAuthorizationWithOptions:forBundleIdentifier:completionHandler:` | `com.apple.*`, `org.pearos.*`, `org.wsbsd.*` are allowed; any other bundle is allowed when it asks (`USERNOTIFICATIONSD_AUTH=deny` refuses), kept in `authorisations.plist` |
| `addNotificationRequest:forBundleIdentifier:withCompletionHandler:` | replies first, then calls the observing application's `willPresentNotification:...` (a silent one gets the alert after 2 s), then writes the record into the store |
| `getDeliveredNotificationsForBundleIdentifier:withCompletionHandler:` | `UNNotification` objects built from the store (title, subtitle, body, identifier, date) |
| `removeAllDeliveredNotificationsForBundleIdentifier:completionHandler:` | removes the application's records |

Classes with Apple's names and coder keys (all keys of the observed archives): `UNNotificationRequest`, `UNNotificationContent`, `UNNotification`.
Store: `<dir>/db2/db`, Apple's schema, written by `../../bsd/usernoted/WSUNStore.m` (the file Notification Center reads).
`usernotificationsd [mach-name [directory]]` (default `com.apple.usernotifications.listener`, `~/Library/Group Containers/group.com.apple.usernoted`); `USERNOTIFICATIONSD_LOG=1` logs.
Job: `launchd/com.apple.usernotifications.listener.plist`.  Build: `sh build.sh OUTDIR` (FreeBSD llvm21, or `CC=clang LD64=ld64.lld`).

## Not done (fraction: the five selectors of the table and 3 of the classes work; the rest of usernoted does not exist here)

* Triggers: a request with a trigger is delivered at once (the trigger classes were not observed).
* `sound`, `icon`, `attachments`, `communicationContext`, `attributedBody`, `filterCriteria`: not decoded; `sound` is lost, the others come back nil.
* Title, subtitle, body, identifier and date are in the store (Apple format); thread, category and userInfo are kept in `extras.plist` beside it (what Apple's record keeps for them was not observed); the other content fields come back as defaults.
* The caller is identified by the argument, not by the audit token of the connection (Apple checks it).
* Other callbacks of the client protocol (`didReceiveNotificationResponse`, ...), pending requests, categories, badges: not observed, not served.
* The banner: the shell still gets it through `bsd/usernoted` (wsbsd protocol); this daemon is not yet the one the image starts.

## Tests (`.github/workflows/usernotificationsd.yml`)

* `cross-build` (Linux): the Mach-O x86_64 daemon with no SDK, links libsqlite3, has Apple's selectors, plist valid.
* `protocol` (macos-15): `test/un_client.m` is Apple's `UserNotifications.framework` client (an embedded `Info.plist` gives it a bundle id); `test/rd.c` redirects its connection from Apple's
  name to the test's name.  The same client runs against Apple's usernoted (reference output) and against this daemon, the expected output is compared, then the store is read with sqlite3.
