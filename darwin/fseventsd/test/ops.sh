# ops scenarios: sh ops.sh DIR   (compare the output on a Mac and on pearOS)
D=$1; N='s#/System/Volumes/Data##; s#/private/tmp/fw#<D>#; s#/root/fsd/t#<D>#; s# id[+ ][-0-9]*##; /^base/d'
run() { echo "== $1"; ./fsprobe ops $D 1 "$2" 2>&1 | sed -e "$N" | sort | uniq -c; }
run "hard link: create, ln, rm original" "create:h1 ln:h1:h2 rm:h1 rm:h2"
run "hard link kept: create, ln, rm one" "create:h3 ln:h3:h4 sleep:1 rm:h3 sleep:1 rm:h4"
run "rename after a gap" "create:g1 sleep:1.5 mv:g1:g2 sleep:1.5 rm:g2"
run "rename after a long gap" "create:g3 sleep:4 mv:g3:g4 sleep:4 rm:g4"
run "dir and chmod, touch, append" "mkdir:d1 create:d1/f chmod:d1/f touch:d1/f append:d1/f sleep:1 rm:d1/f rmdir:d1"
