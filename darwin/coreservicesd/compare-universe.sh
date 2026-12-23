#!/bin/sh
# compare-universe.sh REFERENCE: runs csd-selftest (our coreservicesd and the csd-univ client in one process) and diffs the universe it prints against REFERENCE, a dump made
# with `csd-univ com.apple.CoreServices.coreservicesd 0` against the Mac's own coreservicesd on the same machine (research/docs/csd-universe/apple.txt).  Needs a pearOS system
# (darwinator).  Pointers are not printed, so a run differs only where the two daemons differ.  Expected differences: see research/docs/CORESERVICESD-WIRE.md "Compared with Apple's daemon".
H="$(cd "$(dirname "$0")" && pwd)"; P="${OUT:-$H/out}"
[ -x "$P/csd-selftest" ] && [ -n "$1" ] || { echo "usage: OUT=dir-with-csd-selftest sh compare-universe.sh REFERENCE"; exit 2; }
"$P/csd-selftest" 0 2>/dev/null > /tmp/csd-ours.$$ || true
sed -n '/session root/,$p' "$1" | grep -v "string at\|  map " > /tmp/csd-ref.$$
sed -n '/session root/,$p' /tmp/csd-ours.$$ | grep -v "string at\|  map " > /tmp/csd-own.$$
diff -u /tmp/csd-ref.$$ /tmp/csd-own.$$ && echo IDENTICAL
rm -f /tmp/csd-ours.$$ /tmp/csd-ref.$$ /tmp/csd-own.$$
