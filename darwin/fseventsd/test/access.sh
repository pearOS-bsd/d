# who sees what: sh access.sh DIR USERCMD   (run as root; USERCMD runs a command as an unprivileged user, e.g. "sudo -u alex" on a Mac, "su -m nobody -c" on FreeBSD)
# a root-only directory, a public one, a file only root can read in the public one, and a path that is gone when the event is delivered
D=$1; AS=$2; H=$(cd "$(dirname "$0")" && pwd)
rm -rf $D; mkdir -p $D/pub $D/priv; chmod 755 $D $D/pub; chmod 700 $D/priv; cp $H/fsprobe $D/fsprobe; chmod 755 $D/fsprobe
if [ "${AS#su }" != "$AS" ]; then $AS "FSPROBE_EXTERNAL=1 $D/fsprobe watch $D 6" > $D.out 2>&1 & else FSPROBE_EXTERNAL=1 $AS $D/fsprobe watch $D 6 > $D.out 2>&1 & fi
sleep 3
$D/fsprobe ops $D 0 "create:pub/seen create:priv/hidden mkdir:priv/sub create:priv/sub/deep create:pub/rootonly chmod:pub/rootonly create:pub/gone rm:pub/gone" >/dev/null	# a Mach-O program does them: native FreeBSD processes make no events on pearOS
wait
sed -n 's#^event id+[-0-9]* flags \(0x[0-9a-f]*\) .*/\([^/]*/[^/]*\)$#\2#p' $D.out | sort -u
