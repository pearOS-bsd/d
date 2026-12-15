#!/bin/sh
# sh probe-all.sh DIR [apple|ours]: every bare command in its own process (see pbwire.c); transcripts for the table in pbcore.c
D="${1:?dir}"; S="${2:-apple}"
for c in resolve-all-promises resolve-pboard-promises unique-promise-file make-generation-local set-expiration-date get-is-excluded-from-history \
  set-is-excluded-from-history get-paste-source detect-patterns detect-values detect-metadata restrict-extension restrict-extension-process \
  paste-general-notification set-data-flags no-such-command; do
	echo "#### $c"; timeout 20 "$D/pbwire" "$S" "$c" 2>&1 | sed -n "/^== $c/,\$p"
done
