D=$1
N='s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d'
echo "== S1 file events"; ./fsprobe watch $D 1 2>&1 | sed -e "$N"
echo "== S2 replay since the first run's base"; ./fsprobe watch $D 0 > /tmp/s2a.out 2>&1; B=$(grep '^base' /tmp/s2a.out | cut -d' ' -f2); sleep 1
./fsprobe watch $D 0 $B 2>&1 | sed -e "$N" | sort | uniq -c
echo "== S3 directory level (no FileEvents)"; FSPROBE_FLAGS=2 ./fsprobe watch $D 1 2>&1 | sed -e "$N"
echo "== S4 info"; ./fsprobe info $D 2>&1 | sed -e 's/uuid [0-9A-F-]*/uuid <UUID>/'; ./fsprobe info /dev | sed -e 's/uuid [0-9A-F-]*/uuid <UUID>/'
echo "== S5 purge (run as root on both) and before"; ${PURGE_PREFIX} ./fsprobe purge $D 1; ./fsprobe before $D 1
