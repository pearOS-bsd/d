#!/bin/sh
# queries-attrs.sh ROOT MDFIND: queries on the attributes added on 2026-12-23 (types, kinds, node count ...); the Mac's answers (expected-queries-attrs-apple.txt) are to be recorded when the Mac VM is not loaded; paths are printed relative to ROOT, sorted
R="$1"; F="${2:-mdfind}"
# QRETRY=n repeats a run that answers nothing (default 0).  The lab's darwinator loses about 1 client connection in 20 whatever the server is (docs/development/MDS.md, "the flake"): a test run
# on the lab needs QRETRY=3 until the workqueue emulation of darwinator is fixed; the Mac needs none.
# needs a hidden file: echo .x > ROOT/a/.hidden (and a short wait on the Mac for the index)
TO=; command -v timeout >/dev/null && TO="timeout ${QTIMEOUT:-15}"
run() { n=0; while :; do if o=$($TO "$F" "$@" 2>&1) && [ -n "$o" ]; then printf '%s\n' "$o"; return; fi; n=$((n+1)); [ $n -gt ${QRETRY:-0} ] && break; done; printf '%s\n' "$o"; }
q() { printf '== %s\n' "$1"; shift; run "$@" | sed "s|^$R||; s|^/System/Volumes/Data$R||" | sort; }
q 'content type json' -onlyin "$R" 'kMDItemContentType == "public.json"'
q 'kind plain text' -onlyin "$R" 'kMDItemKind == "Plain Text Document"'
q 'kind Application' -onlyin "$R" 'kMDItemKind == "Application"'
q 'kind PDF' -onlyin "$R" 'kMDItemKind == "PDF document"'
q 'type tree text' -onlyin "$R" 'kMDItemContentTypeTree == "public.text"'
q 'type tree content' -onlyin "$R" 'kMDItemContentTypeTree == "public.content"'
q 'type shell script' -onlyin "$R" 'kMDItemContentType == "public.shell-script"'
q 'type markdown' -onlyin "$R" 'kMDItemContentType == "net.daringfireball.markdown"'
q 'invisible' -onlyin "$R" 'kMDItemFSInvisible == 1'
q 'ext hidden' -onlyin "$R" 'kMDItemFSIsExtensionHidden == 1'
q 'node count' -onlyin "$R" 'kMDItemFSNodeCount > 2'
q 'physical size' -onlyin "$R" 'kMDItemPhysicalSize > 0'
