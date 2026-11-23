"""Print each NE export as global-seg_off name (ne_link's numbering, tools/modules.txt order).
   py -3 tools/nemap.py > work/exports.txt"""
import sys, os
sys.path.insert(0, os.path.join(os.environ.get('PCRECOMP', '../pcrecomp-w311'), 'tools', 'ne'))
from ne_parse import parse_ne
base = 0
for m in open('tools/modules.txt').read().split():
    ne = parse_ne('work/w311/sys/' + m)
    for e in ne.entries:
        if e.segment and e.segment != 0xFE:
            print('seg%03d_%04X %s.%d %s' % (base + e.segment, e.offset, m.split('.')[0], e.ordinal, e.name))
    base += len(ne.segments)
