#!/bin/sh
# Boot, and while the run stops at an unlifted target, seed it and relink.
cd "$(dirname "$0")/.." || exit 1
P=${PCRECOMP:-../pcrecomp-w311}
MODS=$(sed 's|^|work/w311/sys/|' tools/modules.txt | tr '\n' ' ')
cmd.exe //c "$(cygpath -w "$PWD/build.cmd")" > work/build.log 2>&1 || { grep -E "error|LNK" work/build.log | head; exit 1; }
for i in $(seq ${N:-10}); do
  [ -d work/root/WINDOWS ] && py -3 tools/mkgrp.py work/root/WINDOWS
  PCRECOMP_MUTE=1 timeout ${SECS:-60} build/w311.exe --mute --watchdog ${WD:-40} > work/run.log 2>&1
  grep -qE "unlifted target|call miss" work/run.log || { echo "no miss"; tail -5 work/run.log; exit 0; }
  py -3 $P/tools/ne/seed_misses.py work/run.log --seeds tools/seeds.json $MODS || exit 1
  sh tools/relink.sh || exit 1
done
