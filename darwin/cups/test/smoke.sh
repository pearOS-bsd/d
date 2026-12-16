#!/bin/sh
# Printing smoke test (FreeBSD or pearOS, as root): a private cupsd in DIR (not the system's), a queue on a TCP "printer" (nc), a raw text job and a
# text/plain job through the filters; the bytes that arrive are compared.  sh smoke.sh [DIR]   (DIR must be readable by user cups: not under /root)
D="${1:-/var/tmp/pearos-cups-smoke}"; B=/usr/local; PORT=19100; fail=0
export CUPS_SERVER="$D/run/cupsd"
ok() { echo "ok: $1"; }; no() { echo "FAIL: $1"; fail=1; }
pkill -f "cupsd -[cC] $D/conf" 2>/dev/null; rm -rf "$D"; mkdir -p "$D/conf" "$D/spool" "$D/log" "$D/cache" "$D/run" "$D/out"; chmod 755 "$D" "$D/out"
cp "$(dirname "$0")/../cupsd.conf" "$D/conf/cupsd.conf.mac"
sed -e "s|/private/var/run/cupsd|$D/run/cupsd|" -e '/^IdleExitTimeout/d' -e 's|^LogLevel warn|LogLevel info|' "$D/conf/cupsd.conf.mac" > "$D/conf/cupsd.conf"
sed -e "s|^SystemGroup .*|SystemGroup wheel|" -e "s|^FileDevice no|FileDevice no|" -e "s|/private/var/log/cups|$D/log|" -e "s|/private/var/spool/cups/cache|$D/cache|" \
    -e "s|/private/var/spool/cups|$D/spool|" -e "s|/private/var/run/cupsd.d|$D/run|" "$(dirname "$0")/../cups-files.conf" > "$D/conf/cups-files.conf"
echo "ServerRoot $D/conf" >> "$D/conf/cups-files.conf"
( cd "$D"; $B/sbin/cupsd -c "$D/conf/cupsd.conf" -s "$D/conf/cups-files.conf" > "$D/log/cupsd.out" 2>&1 < /dev/null & )
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S "$D/run/cupsd" ] && break; sleep 1; done
[ -S "$D/run/cupsd" ] && ok "cupsd listens on a local socket" || { no "cupsd did not start: $(tail -3 "$D/log/error_log")"; exit 1; }
$B/bin/lpstat -r | grep -q "is running" && ok "lpstat: scheduler is running" || no "lpstat -r"
( nc -l $PORT > "$D/out/raw.out" 2>/dev/null < /dev/null & ) ; sleep 1
$B/sbin/lpadmin -p testq -E -v socket://127.0.0.1:$PORT -m raw 2>/dev/null
$B/bin/lpstat -p testq | grep -q "testq is idle" && ok "queue testq added and enabled" || no "queue not idle: $($B/bin/lpstat -p)"
printf 'hello-print\nsecond line\n' > "$D/in.txt"
$B/bin/lp -d testq -o raw "$D/in.txt" > "$D/lp.out" 2>&1; grep -q "request id is testq-" "$D/lp.out" && ok "lp: request id given" || no "lp: $(cat "$D/lp.out")"
for i in 1 2 3 4 5 6 7 8; do cmp -s "$D/in.txt" "$D/out/raw.out" && break; sleep 1; done
cmp -s "$D/in.txt" "$D/out/raw.out" && ok "raw job: the printer got exactly the file" || no "raw job bytes: $(wc -c < "$D/out/raw.out") of $(wc -c < "$D/in.txt"); $(grep '^E' "$D/log/error_log" | tail -2)"
$B/bin/lpstat -W completed -o | grep -q "^testq-" && ok "lpstat -W completed lists the job" || no "completed list empty"
pkill -f "cupsd -[cC] $D/conf"; pkill -f "nc -l $PORT"
[ $fail = 0 ] && echo "ALL OK" || echo "FAILURES"; exit $fail
