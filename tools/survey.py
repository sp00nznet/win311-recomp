#!/usr/bin/env python3
"""Stage 1 survey: the kernel boundary of Windows 3.11's 16-bit modules.

    py -3 tools/survey.py work/w311/sys/KRNL386.EXE work/w311/sys/USER.EXE ...

Linear-sweeps every NE code segment with capstone (16-bit) and counts the
instructions that leave the module without an import: int 21h (DOS),
2Fh (multiplex: 16xx = Windows/DPMI/VxD), 31h (DPMI), and others, with the
function number from the nearest `mov ah/ax, imm` before each site. A linear
sweep over 16-bit code also decodes some data, so counts are upper bounds.
"""
import collections
import os
import sys

import capstone

sys.path.insert(0, os.path.join(os.environ.get('PCRECOMP', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'pcrecomp-w311')), 'tools', 'ne'))
from ne_parse import parse_ne  # noqa: E402


def survey(path):
    ne = parse_ne(path)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
    ints = collections.Counter()
    fns = collections.defaultdict(collections.Counter)
    for i, s in enumerate(ne.segments, 1):
        if s.flags & 1:   # data segment
            continue
        d, off, last = s.data, 0, {}
        while off < len(d):
            insn = next(md.disasm(d[off:off + 16], off), None)
            if insn is None:
                off += 1
                continue
            m, o = insn.mnemonic, insn.op_str
            if m == 'mov' and (o.startswith('ax, 0x') or o.startswith('ah, 0x')):
                try:
                    v = int(o.split(', ')[1], 16)
                    last = {'ax': v, 'ah': v} if o[:2] == 'ax' else {'ah': v}
                    if o[:2] == 'ax':
                        last['ah'] = v >> 8
                except ValueError:
                    pass
            if m == 'int':
                v = int(o, 16) if o.startswith('0x') else int(o)
                ints[v] += 1
                if v == 0x21:
                    fns[v]['%02Xh' % last['ah'] if 'ah' in last else '?'] += 1
                elif v in (0x2F, 0x31):
                    fns[v]['%04Xh' % last['ax'] if 'ax' in last else ('%02Xh..' % last['ah'] if 'ah' in last else '?')] += 1
                last = {}
            elif m in ('call', 'jmp', 'ret', 'retf', 'iret'):
                last = {}
            off += insn.size
    mods = ne.module_names
    print('== %s: %d segments, imports %s' % (os.path.basename(path), len(ne.segments), ', '.join(mods) or '-'))
    for v, n in sorted(ints.items()):
        top = ', '.join('%s:%d' % kv for kv in sorted(fns[v].items())) if v in fns else ''
        print('  int %02Xh %4d  %s' % (v, n, top))


if __name__ == '__main__':
    for p in sys.argv[1:]:
        survey(p)
