"""minimal PS2 ELF reader: image, symbols, relocations"""
import struct
class Elf:
    def __init__(s, path):
        d = s.d = open(path,'rb').read()
        shoff, = struct.unpack_from('<I', d, 0x20)
        shentsize, shnum, shstrndx = struct.unpack_from('<HHH', d, 0x2e)
        s.sh = []
        for i in range(shnum):
            s.sh.append(struct.unpack_from('<10I', d, shoff+i*shentsize))
        strs = s.sh[shstrndx]
        def nm(off, tab):
            o = tab[4]+off; return d[o:d.index(b'\0',o)].decode('latin1')
        s.secs = {nm(h[0],strs): h for h in s.sh}
        m = s.secs['main']
        s.base, s.filesz = m[3], m[5]
        s.image = bytearray(d[m[4]:m[4]+m[5]])
        s.memsz = struct.unpack_from('<I', d, 52+20)[0]
        s.end = s.base + s.memsz
        st, sy = s.secs['.strtab'], s.secs['.symtab']
        s.syms = []
        for i in range(sy[5]//16):
            n,v,sz,info,oth,shn = struct.unpack_from('<IIIBBH', d, sy[4]+i*16)
            s.syms.append((v,sz,info&15,info>>4,shn,nm(n,st)))
        r = s.secs['.relmain']
        s.rels = []
        for i in range(r[5]//8):
            o,info = struct.unpack_from('<II', d, r[4]+i*8)
            s.rels.append((o, info&255, info>>8))
    def w(s, a): return struct.unpack_from('<I', s.image, a-s.base)[0]
