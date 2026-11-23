"""mkgrp.py - write Program Manager group files (.GRP) and PROGMAN.INI into
the guest's C:\\WINDOWS, as Windows 3.1 Setup would (Setup builds them over
DDE; this writes the same files directly). No Microsoft bytes: each item's
icon here is a placeholder, and the group says 1 bit per pixel, so Program
Manager re-extracts the real icon from the program (iIcon of pIconPath).

    py -3 tools/mkgrp.py work/root/WINDOWS
    py -3 tools/mkgrp.py --selftest

Format: Microsoft's documented 3.1 group file (GROUPHEADER "PMCC", ITEMDATA,
CURSORSHAPE icon header, then tags); the checksum makes the words sum to 0.
"""
import os
import struct
import sys

GROUPS = [
    ('Main', 'MAIN.GRP', (0, 0, 380, 160), [
        ('File Manager', 'WINFILE.EXE'),
        ('Notepad', 'NOTEPAD.EXE'),
    ]),
    ('Accessories', 'ACCESSOR.GRP', (40, 170, 420, 330), [
        ('Notepad', 'NOTEPAD.EXE'),
        ('Write', 'WRITE.EXE'),
        ('Paintbrush', 'PBRUSH.EXE'),
        ('Clock', 'CLOCK.EXE'),
    ]),
    ('Games', 'GAMES.GRP', (400, 20, 640, 160), [
        ('Solitaire', 'SOL.EXE'),
        ('Minesweeper', 'WINMINE.EXE'),
    ]),
]


def group(name, rect, items):
    n = len(items)
    hdr = 4 + 2 * 3 + 8 + 4 + 2 + 2 + 2 + 1 + 1 + 2 + 2 + 2 * n
    body = bytearray()
    def at():
        return hdr + len(body)
    ioffs = []
    for k, (title, exe) in enumerate(items):
        pt = (16 + (k % 4) * 75, 16 + (k // 4) * 60)
        item = at(); body += b'\0' * 24
        p_hdr = at(); body += struct.pack('<5H2B', 0, 0, 32, 32, 4, 1, 1)
        p_and = at(); body += b'\xff' * 128          # transparent
        p_xor = at(); body += b'\0' * 128
        p_name = at(); body += title.encode() + b'\0'
        p_cmd = at(); body += exe.encode() + b'\0'
        p_path = at(); body += exe.encode() + b'\0'
        struct.pack_into('<2h10H', body, item - hdr, pt[0], pt[1], 0, 12, 128, 128,   # cbHeader: the CURSORSHAPE header alone (PROGMAN cuts that many at pHeader)
                         p_hdr, p_and, p_xor, p_name, p_cmd, p_path)
        ioffs.append(item)
    p_gname = at(); body += name.encode() + b'\0'
    if len(body) % 2:
        body += b'\0'
    cb = hdr + len(body)
    h = bytearray(b'PMCC') + struct.pack('<3H4h2hH2H2B2H', 0, cb, 1, *rect, -1, -1, p_gname,
                                       96, 96, 1, 1, 0, n)
    h += struct.pack('<%dH' % n, *ioffs)
    f = h + body
    f += struct.pack('<3H', 0x8000, 0xFFFF, 10) + b'PMCC'   # tags: start
    f += struct.pack('<3H', 0xFFFF, 0xFFFF, 0)              # end
    if len(f) % 2:
        f += b'\0'
    s = sum(struct.unpack('<%dH' % (len(f) // 2), f)) & 0xFFFF
    struct.pack_into('<H', f, 4, (-s) & 0xFFFF)
    return bytes(f)


def main(a):
    if a == ['--selftest']:
        g = group('T', (0, 0, 10, 10), [('A', 'A.EXE')])
        assert g[:4] == b'PMCC' and sum(struct.unpack('<%dH' % (len(g) // 2), g)) & 0xFFFF == 0
        print('selftest ok')
        return
    win = a[0]
    for name, fn, rect, items in GROUPS:
        open(os.path.join(win, fn), 'wb').write(group(name, rect, items))
    with open(os.path.join(win, 'PROGMAN.INI'), 'w', newline='\r\n') as f:
        f.write('[Settings]\nWindow=20 20 620 460 1\nSaveSettings=0\nMinOnRun=0\nAutoArrange=1\n'
                'Order= 1 2 3\n\n[Groups]\n')
        for k, (_, fn, _, _) in enumerate(GROUPS, 1):
            f.write('Group%d=C:\\WINDOWS\\%s\n' % (k, fn))


if __name__ == '__main__':
    main(sys.argv[1:])
