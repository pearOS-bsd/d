#!/bin/sh
# items.sh ROOT MDLS: Apple's mdls on every item of the test tree (items-tree.sh); dates, owners and the allocated size are hidden (they differ between the Mac and the lab).  Output on stdout.
R="$1"; M="${2:-mdls}"; TO=; command -v timeout >/dev/null && TO="timeout ${QTIMEOUT:-20}"
# QRETRY: the lab's darwinator loses about 1 connection in 20 (docs/development/MDS.md)
find "$R" -name .Spotlight-V100 -prune -o \( ! -name '.*' -o -name .hidden \) -print | sort -f | while read -r p; do
	printf '== %s\n' "$(printf '%s' "$p" | sed "s|^/System/Volumes/Data$R||; s|^$R||")"
	n=0; while :; do o=$($TO "$M" "$p" 2>&1); [ -n "$o" ] && break; n=$((n+1)); [ $n -gt ${QRETRY:-0} ] && break; done
	printf '%s\n' "$o" | sed "s|/System/Volumes/Data$R|ROOT|g; s|$R|ROOT|g" | grep -vE '^kMDItem(FSOwnerUserID|FSOwnerGroupID|PhysicalSize|DateAdded|FSCreationDate|ContentCreationDate|FSContentChangeDate|ContentModificationDate|InterestingDate|DocumentIdentifier)|Ranking|^_kMDItemRecent|UsedDates|LastUsed|UseCount'
done
