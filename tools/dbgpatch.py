"""dbgpatch.py - debug only: print registers on entry to one lifted function.

    py -3 tools/dbgpatch.py seg002_1C87 [seg002_1CC4 ...]   (patch)
    py -3 tools/dbgpatch.py --undo                          (restore)

Edits work/w16/src/segNNN.c in place (a .orig copy beside it); rebuild with
tools/run.sh. The print shows ax..di, ds/es/ss:sp and the top 4 stack words.
"""
import glob
import os
import shutil
import sys

SRC = 'work/w16/src'


def main(a):
    if a == ['--undo']:
        for o in glob.glob(os.path.join(SRC, '*.c.orig')):
            shutil.move(o, o[:-5]); os.utime(o[:-5])
        return
    for fn in a:
        p = os.path.join(SRC, fn.split('_')[0] + '.c')
        if not os.path.exists(p + '.orig'):
            shutil.copy(p, p + '.orig')
        s = open(p).read()
        key = '    RECOMP_ENTER("%s");\n' % fn
        assert key in s, fn
        pr = ('    fprintf(stderr, "DBG %s ax %%04X bx %%04X cx %%04X dx %%04X si %%04X di %%04X ds %%04X es %%04X ss:sp %%04X:%%04X [%%04X %%04X %%04X %%04X]\\n", '
              'cpu->ax, cpu->bx, cpu->cx, cpu->dx, cpu->si, cpu->di, cpu->ds, cpu->es, cpu->ss, cpu->sp, '
              'mem_read16(cpu, cpu->ss, cpu->sp), mem_read16(cpu, cpu->ss, cpu->sp + 2), mem_read16(cpu, cpu->ss, cpu->sp + 4), mem_read16(cpu, cpu->ss, cpu->sp + 6));\n') % fn
        s = s.replace(key, key + pr, 1)
        if not s.startswith('#include <stdio.h>'):
            s = '#include <stdio.h>\n' + s
        open(p, 'w').write(s)


if __name__ == '__main__':
    main(sys.argv[1:])
