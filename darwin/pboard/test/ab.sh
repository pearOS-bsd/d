#!/bin/sh
# A/B of the raw pasteboard messages, on a pearOS system that has the Mac's CoreFoundation (cache disk):
#   sh test/ab.sh DIR      DIR = build output (pbwire built by build-wire.sh); prints the diff of Apple's server and ours, empty = identical
# test/apple-26.7.2.txt is Apple's transcript (macOS 26.7.2, CoreFoundation 5026.6.7.5, in-process server), kept so the comparison can run without it.
D="${1:?dir}"; H="$(cd "$(dirname "$0")" && pwd)"
"$D/pbwire" ours > "$D/ours.txt" 2>&1
[ -x "$D/pbwire" ] && "$D/pbwire" apple > "$D/apple.txt" 2>&1 || cp "$H/apple-26.7.2.txt" "$D/apple.txt"
diff "$D/apple.txt" "$D/ours.txt" | grep -v -e '^[0-9,c]*$' -e 'server ' -e '^---$' ; true
diff -q "$H/apple-26.7.2.txt" "$D/apple.txt" >/dev/null || echo "NOTE: Apple's transcript changed against the kept one"
# two clients (lazy owner, has-entries, a reader that does not wait): Apple's transcript is apple-26.7.2-two-clients.txt
"$D/pbwire" ours 2 > "$D/ours2.txt" 2>&1; diff "$H/apple-26.7.2-two-clients.txt" "$D/ours2.txt" | grep -v -e '^[0-9,c]*$' -e 'server ' -e '^---$'; true
