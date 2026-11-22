#!/bin/sh
# Lift (ne_link, Win16 identity) the modules in tools/modules.txt with the
# seeds in tools/seeds.json, then build. PCRECOMP defaults to ../pcrecomp-w311.
cd "$(dirname "$0")/.." || exit 1
P=${PCRECOMP:-../pcrecomp-w311}
MODS=$(sed 's|^|work/w311/sys/|' tools/modules.txt | tr '\n' ' ')
NE_IDENTITY_SEL=1 py -3 $P/tools/ne/ne_link.py --work work/w16 --seeds tools/seeds.json \
  --shims $P/runtime/win16/identity $MODS > work/ne_link.log 2>&1; grep -q "^image:" work/ne_link.log || { tail work/ne_link.log; exit 1; }
cmd.exe //c "$(cygpath -w "$PWD/build.cmd")" > work/build.log 2>&1 || { grep -E "error|LNK" work/build.log | head; exit 1; }
echo relinked
