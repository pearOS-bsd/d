#!/bin/sh
# test/selftest.sh [OUTDIR]: runs csd-selftest (our coreservicesd + the csd-univ client, one process) on a pearOS system and checks the answers: the universe connects, the FileIDTree root and one
# volume record are there, the volume reference number of "/" is -100, InitVCBFields makes the root node 2, GetByRelativePath numbers the entries of a path 0x10.. below it.
O="${1:-$(dirname "$0")/../out}"
out=$("$O/csd-selftest" 0 2>/dev/null) || { echo "FAIL: csd-selftest did not run"; exit 1; }
fail=0
chk() { echo "$out" | grep -q "$1" && echo "ok   $2" || { echo "FAIL $2"; fail=1; }; }
chk '^10054 kr 00000000 size 00000030 ret 00000000 addr set flag 01' "10054 connects"
chk '^FileIDTree root ref 00000003' "the FileIDTree root is the entry after the session root"
chk '^volume ref 20000002' "the first volume is block 2 of domain 1"
chk '^17024 InitService kr 00000000 ret 00000000 flag 01' "17024"
chk '^17025 .* vref ff9c ok 01' "17025: vref -100"
chk '^17026 .* vref ff9c ok 01' "17026: vref -100"
chk '^17027 InitVCBFields kr 00000000 .* flag 01' "17027"
chk '^17033 GetByRelativePath kr 00000000 .* id 00000013 ok 01' "17033: the fourth component is 0x13"
chk 'chain below node 0002: \[5681ec06 10000002 id 0010 System\]' "the chain below the root node (hash, flags, id, name)"
chk '^17023 GetBootGUID kr 00000000 size 00000068 flag 01' "17023"
chk 'volume vref now 00000064' "the record keeps 100"
exit $fail
