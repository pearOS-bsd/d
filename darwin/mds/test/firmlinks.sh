#!/bin/sh
# The firmlink table of the data volume store: Apple's _MDConfigCopyStoreAttributes (mdcfg attrs) against our mds started WITHOUT MDS_VOLUMES (the real mount points), compared with the Mac's second block of expected-apple.txt.
#   sh firmlinks.sh MDCFG  (on the lab VM, mds serving; prints "firmlinks: identical to the Mac" or the difference)
H="$(cd "$(dirname "$0")" && pwd)"; M="${1:-./mdcfg}"
timeout 30 "$M" attrs /System/Volumes/Data > "${TMPDIR:-/tmp}/fl.$$" 2>&1
g() { grep -a -E '^      /[^ ]+ = string "/System/Volumes/Data' "$1"; }
awk 'BEGIN{RS="\n---\n"} NR==2' "$H/expected-apple.txt" > "${TMPDIR:-/tmp}/fe.$$"
if [ "$(g "${TMPDIR:-/tmp}/fe.$$")" = "$(g "${TMPDIR:-/tmp}/fl.$$")" ] && [ -n "$(g "${TMPDIR:-/tmp}/fl.$$")" ]; then echo "firmlinks: identical to the Mac"; else echo "firmlinks: DIFFERENT"; fi
rm -f "${TMPDIR:-/tmp}/fl.$$" "${TMPDIR:-/tmp}/fe.$$"
