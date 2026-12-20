# S2 replay: first run records history, second run replays since the first run's base
# usage: sh s2.sh DIR   (env FSPROBE_* as for the target)
D=$1
./fsprobe watch $D 0 > /tmp/s2a.out 2>&1
B=$(grep '^base' /tmp/s2a.out | cut -d' ' -f2)
sleep 1
echo "== replay since first base"
./fsprobe watch $D 0 $B 2>&1 | sed -e "s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d" | sort | uniq -c
echo "== dirs mode"
FSPROBE_FLAGS=2 ./fsprobe watch $D 1 2>&1 | sed -e "s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d"
