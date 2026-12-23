#!/bin/sh
# Lab test of emptyshelld on a pearOS system (darwinator loaded, kern.darwinator.dyld=1), as root.  Uses its OWN launchd (a second launchd does not take the system's bootstrap
# port: only its children use it), never kills a launchd, and leaves nothing behind.
#   sh lab.sh LAUNCHD EMPTYSHELLD CLIENT [DIR]
# (The client starts 4 s after the shell: a look-up that races the on-demand start of the job got "Connection invalid" in 1 of 3 runs of the lab; to look at in launchd.)
# The shell serves three names (one per mode) from a table; a client job (RunAtLoad, a child of this launchd) asks each and writes what it got; the test passes when
#   t.shell.reply   answers with the keys of the table (state, count, signedIn)
#   t.shell.empty   answers with an empty dictionary
#   t.shell.none    stays silent (no answer in 3 s)
L="$1"; S="$2"; C="$3"; D="${4:-/root/svc-inventory/run.$$}"
[ -x "$L" ] && [ -x "$S" ] && [ -x "$C" ] || { echo "usage: sh lab.sh LAUNCHD EMPTYSHELLD CLIENT [DIR]"; exit 2; }
mkdir -p "$D"; cd "$D" || exit 2
printf 't.shell.reply\treply\tstate=s:signed-out\tcount=i:0\tsignedIn=b:0\n# comment\nt.shell.empty\treply\nt.shell.none\tnone\n' > table
cat > shell.plist <<P
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>Label</key><string>t.emptyshell</string><key>RunAtLoad</key><true/>
<key>MachServices</key><dict><key>t.shell.reply</key><true/><key>t.shell.empty</key><true/><key>t.shell.none</key><true/></dict>
<key>ProgramArguments</key><array><string>$S</string><string>$D/table</string><string>-v</string></array>
<key>StandardOutPath</key><string>$D/shell.log</string><key>StandardErrorPath</key><string>$D/shell.err</string></dict></plist>
P
cat > client.plist <<P
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>Label</key><string>t.emptyshell.client</string><key>RunAtLoad</key><true/>
<key>ProgramArguments</key><array><string>/bin/sh</string><string>-c</string><string>sleep 4; exec $C t.shell.reply t.shell.empty t.shell.none</string></array>
<key>StandardOutPath</key><string>$D/client.log</string><key>StandardErrorPath</key><string>$D/client.err</string></dict></plist>
P
( cd "$D"; exec "$L" "$D/shell.plist" "$D/client.plist" ) > "$D/launchd.log" 2>&1 &
LP=$!; sleep 14
kill $LP 2>/dev/null; sleep 1; pkill -f "^$S $D/table" 2>/dev/null
echo "--- client"; cat client.log; echo "--- shell"; cat shell.log; echo "--- launchd"; head -20 launchd.log
ok=1
tr '\n\t' '  ' < client.log > one.log		# a description spans lines
grep -q 't.shell.reply: reply .*"signedIn" => <bool: [0-9a-fx]*>: false' one.log || ok=0
grep -q 't.shell.reply: reply .*contents = "signed-out"' one.log || ok=0
grep -q 't.shell.reply: reply .*"count" => <int64: [0-9a-fx]*>: 0' one.log || ok=0
grep -q 't.shell.empty: reply <dictionary: [0-9a-fx]*> { count = 0' one.log || ok=0
grep -q 't.shell.none: no answer' one.log || ok=0
[ $ok = 1 ] && echo PASS || echo FAIL
[ $ok = 1 ]
