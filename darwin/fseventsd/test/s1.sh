D=$1
echo "== S1 file events"; ./fsprobe watch $D 1 2>&1 | sed -e "s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d"
echo "== S1b gap 1.5 s (events split per delivery)"; FSPROBE_GAP=0 ./fsprobe watch $D 1 2>&1 | sed -e "s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d" | sort | uniq -c
