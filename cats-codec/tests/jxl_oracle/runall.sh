#!/bin/bash
# usage: runall.sh files...  prints per-file mean/max and totals
tot=0;n=0;mx=0;fail=0
for f in "$@"; do b=${f%.jxl}; [ -f $b.ref ] || python3 orc.py $f $b.ref >/dev/null 2>&1
 r=$(./cmpf $f $b.ref | tail -1)
 case "$r" in rc=*) echo "$(basename $b) $r"; fail=$((fail+1));; *) m=$(echo $r | awk '{print $2}'); x=$(echo $r | awk '{print $4}'); tot=$(echo "$tot+$m"|bc -l); n=$((n+1)); [ $x -gt $mx ] && mx=$x; [ $x -gt ${LIM:-6} ] && echo "$(basename $b) $r";; esac
done
echo "files $n  fail $fail  avg-mean $(echo "$tot/$n"|bc -l|cut -c1-6)  worst-max $mx"
