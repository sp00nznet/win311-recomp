#!/bin/sh
# Build (if needed) and boot once, muted, no window unless W16_WINDOW=1 (then
# use tools/hiddenrun.py instead). Log in work/run.log.
cd "$(dirname "$0")/.." || exit 1
cmd.exe //c "$(cygpath -w "$PWD/build.cmd")" > work/build.log 2>&1 || { grep -E "error|LNK" work/build.log | head; exit 1; }
export PCRECOMP_MUTE=1
timeout ${SECS:-40} build/w311.exe --mute --watchdog ${WD:-25} > work/run.log 2>&1
echo "rc=$?"; tail -${TAILN:-25} work/run.log
