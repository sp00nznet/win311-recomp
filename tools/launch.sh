#!/bin/sh
# Double-click a Program Manager icon and shoot the guest's framebuffer:
#   sh tools/launch.sh NAME X Y   -> out/NAME_45.png (W16_SHOT time T, default 45)
cd "$(dirname "$0")/.." || exit 1
py -3 tools/mkgrp.py work/root/WINDOWS
T=${T:-45}
PCRECOMP_MUTE=1 W16_INPUT="click $2,$3@28;click $2,$3@28.15" W16_SHOT=$T W16_SHOT_OUT=out/$1 \
  timeout $((T + 10)) build/w311.exe --mute --watchdog $((T + 5)) > work/run_$1.log 2>&1
grep -a "last functions\|miss\|unlifted" work/run_$1.log
py -3 -c "from PIL import Image; Image.open('out/$1_$T.bmp').save('out/$1_$T.png')" 2>/dev/null && echo out/$1_$T.png
