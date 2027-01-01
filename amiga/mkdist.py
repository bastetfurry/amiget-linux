#!/usr/bin/env python3
"""The Workbench version, from amiga/build's pieces (mkhdf.sh first: hd/):
build/wb/, a drawer to copy onto any hard disk partition with the fast
file system, and the same as build/Amiget.lha.

  mkdist.py [FILE...]       the FILEs (folders) on its disk (build/apps/*)

  Amiget         the program (boot/amiget.c), with an icon
  Amiget.base    what the first start makes Amiget.sys and Amiget.img from:
                 "AmigetB2"; ten longs: stage 2's bytes; the kernel, the root, a
                 small disk in pfs's format, each packed and unpacked; the
                 three's sums; then stage 2 and the three gzip streams, each
                 from a block of 512 bytes on
"""
import binascii, gzip, os, re, shutil, struct, sys, time
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(H, '..', 'lisa'))
import mklisa  # noqa: E402
B = os.path.join(H, 'build')
S2 = 0x6000


def rd(*n):
    return open(os.path.join(B, *n), 'rb').read()


def disk(files):
    """as small as they fit: the program makes it bigger"""
    n = 64
    while True:
        try:
            return mklisa.pfs(files, n, b'Hard Disk')
        except SystemExit as e:
            if 'no room' not in str(e):
                raise
            n += 32


def total(d):
    """boot/host.h's sum_of"""
    s = 0
    for (v,) in struct.iter_unpack('>I', d):
        s = ((s << 1 | s >> 31) + v) & 0xffffffff
    return s


def block(d):
    return d + bytes(-len(d) % 512)


def icon(kind, at, tool=None, types=(), window=None):
    """an .info: the penguin, two pixels across for each (they're tall)"""
    src = open(os.path.join(H, '..', 'floppy', 'icon.h')).read()
    data, mask = [[int(x, 16) for x in re.findall(r'0x[0-9a-f]{8}', part)] for part in src.split('icon_mask')]
    wide = lambda v: sum(3 << (2 * i) for i in range(32) if v >> i & 1)
    planes = b''.join(struct.pack('>Q', wide(m & ~d)) for d, m in zip(data, mask))	# white (1)
    planes += b''.join(struct.pack('>Q', wide(d)) for d in data)			# black (2)
    gadget = struct.pack('>I4H3HIIIIIHI', 0, 0, 0, 64, 33, 5, 3, 1, 1, 0, 0, 0, 0, 0, 0)
    d = struct.pack('>HH', 0xE310, 1) + gadget
    d += struct.pack('>BBIIIIIII', kind, 0, tool is not None, bool(types), *at, window is not None, 0, 8192)
    if window:
        d += struct.pack('>4h2BIIIIIII4hH', *window, 255, 255, 0, 0x0240027F, 0, 0, 0, 0, 0, 90, 40, -1, -1, 1)
        d += struct.pack('>ii', 0, 0)
    d += struct.pack('>5hIBBI', 0, 0, 64, 32, 2, 1, 3, 0, 0) + planes
    text = lambda s: struct.pack('>I', len(s) + 1) + s.encode('latin1') + b'\0'
    if tool is not None:
        d += text(tool)
    if types:
        d += struct.pack('>I', 4 * (len(types) + 1)) + b''.join(text(t) for t in types)
    return d


README = """Amiget Linux for the Amiga 500 (based on Nugget Linux)

It needs Kickstart 1.3, 2 MB of fast RAM (an A590's, say), 1 MB besides (512 KB
of chip RAM and 512 KB in the trapdoor, or 1 MB of chip RAM), and a hard disk
partition with the fast file system (FFS).

1. Copy this drawer onto such a partition.
2. Open it, and double-click Amiget.
3. The first time it asks how big Linux's disk may be (2 to 31 MB), and makes
   two files here: Amiget.sys, its system, and Amiget.img, its disk. That
   takes some minutes. From then on it starts at once.

Linux takes the whole machine, so save your work and close your programs
first (a RAD: disk is lost). The Amiga resets once, and Linux is there instead
of Workbench. To get back to Workbench, reset. Linux writes to Amiget.img and to
nothing else on the disk. Don't change that file; to copy or move the
drawer is fine, from AmigaDOS.

To start over with an empty disk, delete Amiget.img (and all that's in it),
and start Amiget again. Amiget.base has to be here for that.

If it says that the memory it needs isn't free: close programs and windows, or
reset and start Amiget before anything else. Big programs in the
startup-sequence can be in the way too.

Copied here from Linux, Amiget may start by its icon but not in a CLI:
"protect Amiget +e" there.

Options, in the icon's tool types (Info in Workbench's menu), as
OPTIONS=..., or after the command in a CLI:
  a500.lace    an interlaced screen, 640 x 512 (640 x 256 otherwise)
  a500.direct  no reset: if Linux doesn't come after it (it has less memory)

This is new. Please have a backup of the disk before you try it.
"""


def crc16(d):
    t = []
    for i in range(256):
        for _ in range(8):
            i = i >> 1 ^ (0xA001 if i & 1 else 0)
        t.append(i)
    c = 0
    for b in d:
        c = c >> 8 ^ t[(c ^ b) & 255]
    return c


def lha(out, files):
    """stored (-lh0-), header level 0: what's big is packed already"""
    t = time.localtime()
    stamp = (t.tm_year - 1980) << 25 | t.tm_mon << 21 | t.tm_mday << 16 | t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec // 2
    with open(out, 'wb') as f:
        for name, d in files:
            n = name.encode('latin1')
            h = b'-lh0-' + struct.pack('<IIIBBB', len(d), len(d), stamp, 0x20, 0, len(n)) + n + struct.pack('<H', crc16(d))
            f.write(bytes([len(h), sum(h) & 255]) + h + d)
        f.write(b'\0')


if __name__ == '__main__':
    sy, kgz, rgz, small = rd('hd', 'Amiget.sys'), rd('kernel.gz'), rd('root.gz'), bytes(disk(sys.argv[1:]))
    k, r = len(rd('kernel.bin')), len(rd('root.romfs'))
    assert len(sy) == S2 + k + r
    fgz = gzip.compress(small, 9, mtime=0)
    kgz, rgz, fgz = block(kgz), block(rgz), block(fgz)
    base = block(b'AmigetB2' + struct.pack('>10I', S2, len(kgz), k, len(rgz), r, len(fgz), len(small),
                                          total(sy[S2:S2 + k]), total(sy[S2 + k:]), total(small)))
    base += sy[:S2] + kgz + rgz + fgz
    files = [
        ('Amiget.info', icon(2, (230, 62), window=(60, 40, 420, 120))),
        ('Amiget/Amiget', rd('hd', 'Amiget')),
        ('Amiget/Amiget.info', icon(3, (40, 12), types=('(OPTIONS=a500.lace)',))),
        ('Amiget/Amiget.base', base),
        ('Amiget/ReadMe', README.encode('latin1')),
        ('Amiget/ReadMe.info', icon(4, (180, 12), tool='SYS:Utilities/More')),
    ]
    shutil.rmtree(os.path.join(B, 'wb'), ignore_errors=True)
    for name, d in files:
        p = os.path.join(B, 'wb', name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'wb').write(d)
    lha(os.path.join(B, 'Amiget.lha'), files)
    print('amiga/build/Amiget.lha: %d KB (the disk in it: %d KB, %d packed)' %
          (os.path.getsize(os.path.join(B, 'Amiget.lha')) // 1024, len(small) // 1024, len(fgz) // 1024))
