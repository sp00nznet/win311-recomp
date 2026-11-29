"""setup.py - the platform-neutral half of setup (setup.sh and tools/setup.ps1 call it):

    1. your Windows 3.11 disks -> work/w311/disks (their files)
       a folder of 1.44 MB images (*.img, *.ima, *.vfd), a .zip of them, a .7z of them
       (needs 7-Zip), or a folder already holding the disks' files
    2. expand them (MS COMPRESS, pcrecomp msexpand.py) -> work/w311/sys
    3. check them against the files the lift was made from
    4. lift (ne_link, tools/modules.txt + tools/seeds.json) -> work/w16
    5. lay out the guest's C:\\ (work/root) as Setup would, with Program Manager's groups

    python tools/setup.py --game DIR [--pcrecomp DIR]
    python tools/setup.py --selftest

Nothing from the disks is ever run: they are read as data and lifted.
"""
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.join(ROOT, 'work')
IMG_EXT = ('.img', '.ima', '.vfd', '.flp')
# What the seeds in tools/seeds.json were found on: Windows 3.11 (retail, six 1.44 MB disks), expanded.
SHA1 = {
    'KRNL386.EXE': 'ffea2fe1fc45c3f553789028eacf24e3b2c92e76',
    'GDI.EXE': 'dfa72fb2a6f8c2fdaf8bed38568d0c075bae75fa',
    'USER.EXE': 'c1d4633239a217b1a32344423da0ab4e9355d332',
    'SHELL.DLL': 'b790f7e1f09424ae2ac5c0713da87520d99e65a8',
    'COMMDLG.DLL': '723812ff91ba135354c51afa624724a1fdbe7dba',
    'OLECLI.DLL': '0ea1d07631898c79db200739a55c91c2701acffe',
    'OLESVR.DLL': '76e6b8f3987b01489f4ca7b1632b7864442a58bf',
    'PBRUSH.DLL': '78cd04a0f7b0e4d87a8fe096107654caf0e44a1d',
    'PROGMAN.EXE': 'd8ee64d7bdc06ec56847aacc94bb420a93260903',
    'WINMINE.EXE': '7d51d060f3bf3a566e6ba24581e1e67648b65073',
    'SOL.EXE': '238c4b2502d4895d7d31d7986baa7c3a6decba31',
    'NOTEPAD.EXE': 'b9bc578f067d4e4d893d9fc1432756b1dec59b26',
    'WINFILE.EXE': '98b951ea2c212111a9666cd36823782afba47378',
    'WRITE.EXE': '60e30536b323d0239c07a56d6d20d20ddefa28df',
    'PBRUSH.EXE': 'ef83fc4c664bdebd7dba066a5923d40cf2d36725',
    'CLOCK.EXE': '1a4c74a5bd6e7e68281c8e6e463f3af10d9b77d8',
}


def fail(why):
    print('Setup stopped: ' + why, file=sys.stderr)
    sys.exit(1)


def fat12_files(img):
    """(name, bytes) for each file in a FAT12 floppy image's root directory."""
    bps, spc, res, nfat, nroot = struct.unpack_from('<HBHBH', img, 11)
    spf = struct.unpack_from('<H', img, 22)[0]
    if bps not in (512, 1024) or not spc or not nfat or not spf:
        return
    fat = img[res * bps:(res + spf) * bps]
    root = (res + nfat * spf) * bps
    data = root + (nroot * 32 + bps - 1) // bps * bps
    for i in range(nroot):
        e = img[root + i * 32:root + i * 32 + 32]
        if len(e) < 32 or e[0] == 0:
            break
        if e[0] == 0xE5 or e[11] & 0x18:   # deleted, volume label, directory
            continue
        name = e[:8].decode('latin-1').rstrip() + ('.' + e[8:11].decode('latin-1').rstrip() if e[8:11].strip() else '')
        cl, size = struct.unpack_from('<HI', e, 26)
        out = bytearray()
        while 2 <= cl < 0xFF8 and len(out) < size:
            at = data + (cl - 2) * spc * bps
            out += img[at:at + spc * bps]
            v = struct.unpack_from('<H', fat, cl * 3 // 2)[0]
            cl = v >> 4 if cl & 1 else v & 0xFFF
        yield name, bytes(out[:size])


def find_images(d):
    out = []
    for dp, _, fs in os.walk(d):
        out += [os.path.join(dp, f) for f in fs if f.lower().endswith(IMG_EXT)]
    return sorted(out)


def unpack(src, tmp):
    """src (a folder, .zip or .7z) -> a folder holding the images or the disks' files."""
    if os.path.isdir(src):
        if find_images(src):
            return src
        for f in sorted(os.listdir(src)):   # a folder with the archive in it
            if f.lower().endswith(('.zip', '.7z')):
                return unpack(os.path.join(src, f), tmp)
        return src
    if src.lower().endswith('.zip'):
        zipfile.ZipFile(src).extractall(tmp)
        return tmp
    if src.lower().endswith('.7z'):
        z = shutil.which('7z') or shutil.which('7za') or shutil.which('7zz')
        if not z and os.name == 'nt':
            z = next((p for p in (r'C:\Program Files\7-Zip\7z.exe', r'C:\Program Files (x86)\7-Zip\7z.exe') if os.path.exists(p)), None)
        if not z:
            fail('%s is a .7z: install 7-Zip (Linux: p7zip or 7zip), or unpack it and choose the folder.' % src)
        subprocess.run([z, 'x', '-y', '-o' + tmp, src], check=True, stdout=subprocess.DEVNULL)
        return tmp
    fail('%s is not a folder, .zip or .7z' % src)


def disks(src):
    out = os.path.join(W, 'w311', 'disks')
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        d = unpack(src, tmp)
        imgs = find_images(d)
        n = 0
        if imgs:
            for p in imgs:
                for name, b in fat12_files(open(p, 'rb').read()):
                    open(os.path.join(out, name.upper()), 'wb').write(b)
                    n += 1
            print('  %d disk images, %d files' % (len(imgs), n))
        else:   # the disks' files themselves
            for dp, _, fs in os.walk(d):
                for f in fs:
                    shutil.copyfile(os.path.join(dp, f), os.path.join(out, f.upper()))
                    n += 1
            print('  %d files' % n)
    if not any(f.startswith('KRNL386.') for f in os.listdir(out)):
        fail('no KRNL386 on those disks: choose the folder with your Windows 3.11 disk images.')
    return out


def expand(pcr, dsk):
    sysd = os.path.join(W, 'w311', 'sys')
    os.makedirs(sysd, exist_ok=True)
    subprocess.run([sys.executable, os.path.join(pcr, 'tools', 'formats', 'msexpand.py'), dsk, sysd], check=True, stdout=subprocess.DEVNULL)
    for f in os.listdir(dsk):   # files stored uncompressed
        if not f.endswith('_') and not os.path.exists(os.path.join(sysd, f)):
            shutil.copyfile(os.path.join(dsk, f), os.path.join(sysd, f))
    for f in os.listdir(sysd):
        if f != f.upper():
            os.replace(os.path.join(sysd, f), os.path.join(sysd, f.upper()))
    k = os.path.join(sysd, 'KRNL386.EXE')
    if not os.path.exists(k):
        fail('KRNL386.EXE did not expand.')
    bad = [m for m, h in SHA1.items() if not os.path.exists(os.path.join(sysd, m))
           or hashlib.sha1(open(os.path.join(sysd, m), 'rb').read()).hexdigest() != h]
    if bad:
        fail('these are not the Windows 3.11 disks the lift is made for (%s differ). It needs the retail '
             'Windows 3.11 disks (six 1.44 MB), not Windows for Workgroups.' % ', '.join(bad))
    return sysd


def lift(pcr, sysd):
    mods = [os.path.join(sysd, m.strip()) for m in open(os.path.join(ROOT, 'tools', 'modules.txt')) if m.strip()]
    miss = [os.path.basename(m) for m in mods if not os.path.exists(m)]
    if miss:
        fail('not on your disks: ' + ', '.join(miss))
    env = dict(os.environ, NE_IDENTITY_SEL='1')
    log = os.path.join(W, 'ne_link.log')
    with open(log, 'w') as lf:
        r = subprocess.run([sys.executable, os.path.join(pcr, 'tools', 'ne', 'ne_link.py'), '--work', os.path.join(W, 'w16'),
                            '--seeds', os.path.join(ROOT, 'tools', 'seeds.json'),
                            '--shims', os.path.join(pcr, 'runtime', 'win16', 'identity')] + mods,
                           env=env, stdout=lf, stderr=subprocess.STDOUT)
    if 'image:' not in open(log).read():   # ponytail: ne_link's exit code is not its result; relink.sh greps the same line
        print(open(log).read()[-2000:], file=sys.stderr)
        fail('the lift (ne_link) failed: see work/ne_link.log')


PROG_EXT = ('.EXE', '.HLP', '.BMP', '.GRP', '.WRI', '.TXT')
SYSTEM_ONLY = ('KRNL386.EXE', 'KRNL286.EXE', 'GDI.EXE', 'USER.EXE')


def root(sysd):
    """C:\\WINDOWS as Setup lays it out (w311host.c build_root does the same on Windows)."""
    r = os.path.join(W, 'root')
    for d in ('WINDOWS/SYSTEM', 'WINDOWS/TEMP'):
        os.makedirs(os.path.join(r, d), exist_ok=True)
    for f in os.listdir(sysd):
        prog = f.endswith(PROG_EXT) and f not in SYSTEM_ONLY
        shutil.copyfile(os.path.join(sysd, f), os.path.join(r, 'WINDOWS' if prog else 'WINDOWS/SYSTEM', f))
    subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'mkgrp.py'), os.path.join(r, 'WINDOWS')], check=True)


def selftest():
    # a 1.44 MB image with one file, HELLO.TXT, two clusters long
    img = bytearray(1474560)
    struct.pack_into('<HBHBHH', img, 11, 512, 1, 1, 2, 224, 2880)
    struct.pack_into('<H', img, 22, 9)
    fat = 512
    img[fat:fat + 6] = bytes([0xF0, 0xFF, 0xFF, 0x03, 0xF0, 0xFF])   # cluster 2 -> 3 -> end
    rootd = (1 + 2 * 9) * 512
    img[rootd:rootd + 11] = b'HELLO   TXT'
    struct.pack_into('<HI', img, rootd + 26, 2, 600)
    data = rootd + 224 * 32
    img[data:data + 600] = b'x' * 600
    assert list(fat12_files(bytes(img))) == [('HELLO.TXT', b'x' * 600)]
    print('selftest ok')


def main(a):
    if a == ['--selftest']:
        return selftest()
    game = pcr = None
    for i, x in enumerate(a):
        if x == '--game':
            game = a[i + 1]
        if x == '--pcrecomp':
            pcr = a[i + 1]
    pcr = os.path.abspath(pcr or os.environ.get('PCRECOMP') or os.path.join(ROOT, '..', 'pcrecomp-w311'))
    if not os.path.exists(os.path.join(pcr, 'tools', 'ne', 'ne_link.py')):
        fail('pcrecomp (branch w311) is not at %s' % pcr)
    if not game:
        fail('no disks given: --game DIR')
    print('  reading your disks: ' + game)
    sysd = expand(pcr, disks(game))
    print('  lifting %d modules (a few minutes)' % len(open(os.path.join(ROOT, 'tools', 'modules.txt')).read().split()))
    lift(pcr, sysd)
    root(sysd)
    print('  ok')


if __name__ == '__main__':
    main(sys.argv[1:])
