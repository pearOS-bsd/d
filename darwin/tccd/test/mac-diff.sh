# Differential test on a Mac (SIP off, amfi_get_out_of_my_way): in ~/daemons-full/tcc put mgmt (mgmt.c, signed with mgmt.entitlements), mgmt-u (the same, signed without),
# tccd (build.sh), redirect.c (IconServices/test); `sh mac-diff.sh` runs every call against Apple's tccd and against ours and prints the differences.  The user's TCC.db is put back.
cd ~/daemons-full/tcc
clang -dynamiclib redirect.c -o redirect.dylib 2>&1 | head -3
codesign -f -s - tccd 2>/dev/null
B=$PWD
plist() { printf '<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>Label</key><string>%s</string><key>ProgramArguments</key><array><string>%s/tccd</string><string>%s=%s</string></array><key>EnvironmentVariables</key><dict><key>TCCD_DB</key><string>%s</string><key>HOME</key><string>%s</string></dict><key>MachServices</key><dict><key>%s</key><true/></dict><key>StandardErrorPath</key><string>%s</string></dict></plist>' $1 $B $2 $3 $4 $HOME $3 $5; }
rm -f user.db sys.db user.log sys.log
plist com.pearos.t.tccd user com.pearos.t.tccd $B/user.db $B/user.log > u.plist
plist com.pearos.t.tccd.system system com.pearos.t.tccd.system $B/sys.db $B/sys.log > s.plist
S() { echo pear | sudo -S -p "" "$@"; }
launchctl bootout gui/501/com.pearos.t.tccd 2>/dev/null; S launchctl bootout system/com.pearos.t.tccd.system 2>/dev/null
cp s.plist /tmp/com.pearos.t.tccd.system.plist; S chown root:wheel /tmp/com.pearos.t.tccd.system.plist
launchctl bootstrap gui/501 $B/u.plist; S launchctl bootstrap system /tmp/com.pearos.t.tccd.system.plist
export DB0="$HOME/Library/Application Support/com.apple.TCC/TCC.db"
S() { :; }
run() { for c in "set kTCCServiceCamera com.apple.TextEdit 1" "info kTCCServiceCamera" "infoid com.apple.TextEdit" "set kTCCServiceCamera com.apple.TextEdit 0" "info kTCCServiceCamera" "resetid kTCCServiceCamera com.apple.TextEdit" "info kTCCServiceCamera" "setpath kTCCServiceCamera /bin/ls 1" "info kTCCServiceCamera" "resetpath kTCCServiceCamera /bin/ls" "set kTCCServiceListenEvent com.apple.TextEdit 1" "info kTCCServiceListenEvent" "set kTCCServiceMicrophone com.apple.TextEdit 0" "resetid kTCCServiceAll com.apple.TextEdit" "infoid com.apple.TextEdit" "set kTCCServiceBogus com.apple.TextEdit 1" "reset kTCCServiceBogus" "set kTCCServiceCamera com.apple.TextEdit 1" "reset kTCCServiceCamera" "info kTCCServiceCamera"; do echo "=== $c"; ./mgmt $c 2>/dev/null | sed -E 's/[0-9]{4}-[0-9-]+ [0-9:]+ \+0000/DATE/; s/<CFBundle [^>]*>/CFBundle /; s/0x[0-9a-f]{6,}//g'; done; for c in "set kTCCServiceCamera com.apple.TextEdit 1" "info kTCCServiceCamera" "reset kTCCServiceCamera"; do echo "=== unentitled $c"; ./mgmt-u $c 2>/dev/null; done; }
# Apple's tccd (the user's own database is put back afterwards)
cp "$DB0" user.keep
run > apple.out
cp user.keep "$DB0"
export IS_REDIRECT=com.apple.tccd.system=com.pearos.t.tccd.system,com.apple.tccd=com.pearos.t.tccd DYLD_INSERT_LIBRARIES=$PWD/redirect.dylib
run > ours.out
unset DYLD_INSERT_LIBRARIES IS_REDIRECT
diff apple.out ours.out; echo "diff rc=$?"; wc -l apple.out ours.out; tail -15 user.log; tail -5 sys.log
sqlite3 user.db "select service,client,client_type,auth_value,auth_reason,auth_version,hex(csreq),policy_id,indirect_object_identifier_type,indirect_object_identifier,flags,boot_uuid from access"
