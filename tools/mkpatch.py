#!/usr/bin/env python3
"""Makes the files the launcher applies (see ps3/launcher/launcher.c).
  mkpatch.py full  NEW.self OUT        the whole game, compressed (game_full.bin)
  mkpatch.py delta OLD.self NEW.self OUT   what turns OLD into NEW (patch.bin)"""
import struct, subprocess, sys, zlib, os, tempfile

def crc(p):
    return zlib.crc32(open(p, 'rb').read()) & 0xFFFFFFFF

def zst(args, out):
    subprocess.check_call(['zstd', '-q', '-19', '--long=27', '-f'] + args + ['-o', out])
    return open(out, 'rb').read()

mode = sys.argv[1]
with tempfile.TemporaryDirectory() as t:
    tmp = os.path.join(t, 'x.zst')
    if mode == 'full':
        new, out = sys.argv[2], sys.argv[3]
        body = zst([new], tmp)
        hdr = struct.pack('>4sIIII', b'CVSP', 0, 0, crc(new), os.path.getsize(new))
    elif mode == 'delta':
        old, new, out = sys.argv[2:5]
        body = zst(['--patch-from=' + old, new], tmp)
        hdr = struct.pack('>4sIIII', b'CVSP', 1, crc(old), crc(new), os.path.getsize(new))
    else:
        sys.exit(__doc__)
    open(out, 'wb').write(hdr + body)
    print('%s: %d bytes (new %s crc %08x)' % (out, len(hdr) + len(body), mode, crc(new)))
