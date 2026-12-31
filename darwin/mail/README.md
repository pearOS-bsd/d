# Mail daemons

pearOS has no maild or accountsd of its own yet. `launchd/` holds the jobs for Apple's `maild`, `accountsd` and
`AccountsUISupportService`, taken from the owner's Mac (`macdeps/framework-resources.sh`, development only). launchd skips a
job whose program is not there, so an image without the Mac's files is not changed.

- Without `AccountsUISupportService`, Mail stops with "XPC service is not properly installed".
- `accountsd` needs `proc_track_dirty` (darwinator, `proc_info` dirty control) and the XPC event publisher routines of d's
  launchd (it publishes `com.apple.accounts.changes`).
- `maild` and the XPC service name a sandbox profile (`/System/Library/Sandbox/Profiles`, macdeps `system-resources.sh`)
  and `maild` asks for a sandbox extension in `/private/var/db/mds/messages/<uid>`.
