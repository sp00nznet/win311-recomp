#!/bin/sh
# launch.sh NAME X Y until it stops missing: seed each miss, relink, again (N rounds)
cd "$(dirname "$0")/.." || exit 1
P=${PCRECOMP:-../pcrecomp-w311}
MODS=$(sed 's|^|work/w311/sys/|' tools/modules.txt | tr '\n' ' ')
for i in $(seq ${N:-8}); do
  sh tools/launch.sh "$@"
  grep -qE "unlifted target|call miss" work/run_$1.log || exit 0
  py -3 $P/tools/ne/seed_misses.py work/run_$1.log --seeds tools/seeds.json $MODS || exit 1
  sh tools/relink.sh || exit 1
done
