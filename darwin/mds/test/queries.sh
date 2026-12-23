#!/bin/sh
# queries.sh ROOT MDFIND [MDLS]: the same queries on both machines; paths are printed relative to ROOT, sorted
R="$1"; F="${2:-mdfind}"
# the lab VM loses about one client connection in 20 (the client gets no answer from the private launchd): a run that times out or answers nothing is repeated, up to 3 times
run() { n=0; while [ $n -lt 3 ]; do if o=$(timeout ${QTIMEOUT:-15} "$F" "$@" 2>&1) && [ -n "$o" ]; then printf '%s\n' "$o"; return; fi; n=$((n+1)); done; printf '%s\n' "$o"; }
q() { printf '== %s\n' "$1"; shift; run "$@" | sed "s|^$R||; s|^/System/Volumes/Data$R||" | sort; }
q 'name == hello' -onlyin "$R" 'kMDItemFSName == "hello"'
q 'name == *.txt' -onlyin "$R" 'kMDItemFSName == "*.txt"'
q 'name == hello c' -onlyin "$R" 'kMDItemFSName == "hello"c'
q 'name == hello* cd' -onlyin "$R" 'kMDItemFSName == "hello*"cd'
q 'content type png' -onlyin "$R" 'kMDItemContentType == "public.png"'
q 'content type plain text' -onlyin "$R" 'kMDItemContentType == "public.plain-text"'
q 'kind Folder' -onlyin "$R" 'kMDItemKind == "Folder"'
q 'display name Tools' -onlyin "$R" 'kMDItemDisplayName == "Tools"'
q 'or' -onlyin "$R" 'kMDItemFSName == "x" || kMDItemFSName == "photo.png"'
q 'and' -onlyin "$R" 'kMDItemFSName == "*.txt" && kMDItemFSName == "n*"'
q 'not' -onlyin "$R" 'kMDItemFSName == "*.txt" && !(kMDItemFSName == "n*")'
q 'size' -onlyin "$R" 'kMDItemFSSize > 2'
q 'name word hello' -onlyin "$R" -name hello
q 'name accents' -onlyin "$R" 'kMDItemFSName == "resume.txt"d'
q 'count all' -onlyin "$R" -count 'kMDItemFSName == "*"'
q 'onlyin subdir' -onlyin "$R/b" 'kMDItemFSName == "*"'
