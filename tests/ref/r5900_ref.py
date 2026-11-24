#!/usr/bin/env python3
"""Interprete de referencia del R5900 (tarea 1.2).

No es un emulador completo: cubre las clases de instruccion que el
recompilador emite de verdad (ver docs/data/inventory.md) para poder
comparar el estado final de registros y memoria contra el codigo traducido
(tests/difftest.py).

Semantica: registros de 64 bits, resultados de 32 bits con extension de signo
(R5900), little-endian, delay slots y ramas "likely".

Instrucciones no soportadas -> `Unsupported` con direccion, palabra y nombre.
"""
import struct

MASK32 = 0xffffffff
MASK64 = 0xffffffffffffffff


class Unsupported(Exception):
    def __init__(self, addr, word, what):
        self.addr, self.word, self.what = addr, word, what
        super().__init__('instruccion no soportada en %08x (%s)%s' %
                         (addr, what, '' if word is None else ' word=%08x' % word))


class MemoryFault(Exception):
    pass


class StepLimit(Exception):
    pass


def s32(v):
    v &= MASK32
    return v - 0x100000000 if v & 0x80000000 else v


def s64(v):
    v &= MASK64
    return v - 0x10000000000000000 if v >> 63 else v


def sext32(v):
    return s32(v) & MASK64


def sext16(v):
    v &= 0xffff
    return (v - 0x10000 if v & 0x8000 else v) & MASK64


def sext8(v):
    v &= 0xff
    return (v - 0x100 if v & 0x80 else v) & MASK64


def trunc_div(a, b):
    q = abs(a) // abs(b)
    return -q if (a < 0) != (b < 0) else q


def f32(x):
    """Redondea a float32 y devuelve los bits."""
    return struct.unpack('<I', struct.pack('<f', x))[0]


def from_f32(u):
    return struct.unpack('<f', struct.pack('<I', u & MASK32))[0]


class GuestMemory:
    """Memoria plana del guest. `base` es la direccion del byte 0 del bloque."""

    def __init__(self, base=0, size=0x2000000, image=None, image_base=0):
        self.base = base
        self.size = size
        self.m = bytearray(size)
        self.log = []
        if image:
            off = image_base - base
            if off < 0 or off + len(image) > size:
                raise ValueError('imagen fuera del bloque de memoria')
            self.m[off:off + len(image)] = image

    def _off(self, a, n):
        a &= MASK32
        o = a - self.base
        if o < 0 or o + n > self.size:
            raise MemoryFault('acceso %08x+%d fuera de [%08x,%08x)' %
                              (a, n, self.base, self.base + self.size))
        return o

    def rd8(self, a):
        return self.m[self._off(a, 1)]

    def rd16(self, a):
        o = self._off(a, 2)
        return self.m[o] | (self.m[o + 1] << 8)

    def rd32(self, a):
        o = self._off(a, 4)
        return int.from_bytes(self.m[o:o + 4], 'little')

    def rd64(self, a):
        o = self._off(a, 8)
        return int.from_bytes(self.m[o:o + 8], 'little')

    def wr8(self, a, v):
        a &= MASK32
        self.log.append((a, 1, v & 0xff))
        self.m[self._off(a, 1)] = v & 0xff

    def wr16(self, a, v):
        a &= MASK32
        v &= 0xffff
        self.log.append((a, 2, v))
        o = self._off(a, 2)
        self.m[o:o + 2] = v.to_bytes(2, 'little')

    def wr32(self, a, v):
        a &= MASK32
        v &= MASK32
        self.log.append((a, 4, v))
        o = self._off(a, 4)
        self.m[o:o + 4] = v.to_bytes(4, 'little')

    def wr64(self, a, v):
        a &= MASK32
        v &= MASK64
        self.log.append((a, 8, v))
        o = self._off(a, 8)
        self.m[o:o + 8] = v.to_bytes(8, 'little')


class State:
    def __init__(self, mem):
        self.r = [0] * 32
        self.rh = [0] * 32            # 64 bits altos de cada GPR (R5900: 128 bits)
        self.hi = 0
        self.lo = 0
        self.hi1 = 0
        self.lo1 = 0
        self.fpr = [0] * 32
        self.fcr31 = 0
        self.cc = 0          # bit de condicion FPU (modelo simplificado)
        self.mem = mem
        self.pc = 0
        self.steps = 0

    def reg(self, n):
        return 0 if n == 0 else self.r[n]

    def set(self, n, v):
        if n:
            self.r[n] = v & MASK64
            self.rh[n] = MASK64 if (v >> 63) & 1 else 0


# --- ejecucion de instrucciones no-rama ------------------------------------

def _lwl(st, rt, addr):
    # Semantica R5900 (PCSX2): la parte izquierda del registro se rellena con
    # los bytes desde la direccion hasta el final de la palabra, con extension
    # de signo a 64 bits.
    k = addr & 3
    mem = st.mem.rd32(addr & ~3)
    mask = (1 << ((3 - k) * 8)) - 1
    shift = (3 - k) * 8
    st.set(rt, sext32((st.reg(rt) & mask) | (mem << shift)))


def _lwr(st, rt, addr):
    k = addr & 3
    mem = st.mem.rd32(addr & ~3)
    mask = ~((1 << ((4 - k) * 8)) - 1) & MASK32 if k else 0
    v = (st.reg(rt) & mask) | (mem >> (k * 8))
    if k == 0:
        st.set(rt, sext32(v))          # sign-extiende los 64 bits
    else:
        st.set(rt, (st.reg(rt) & 0xffffffff00000000) | (v & MASK32))


def _swl(st, rt, addr):
    k = addr & 3
    v = st.reg(rt) & MASK32
    base = addr & ~3
    w = st.mem.rd32(base)
    shift = (3 - k) * 8
    mask = ~((1 << ((k + 1) * 8)) - 1) & MASK32
    st.mem.wr32(base, (v >> shift) | (w & mask))


def _swr(st, rt, addr):
    k = addr & 3
    v = st.reg(rt) & MASK32
    base = addr & ~3
    w = st.mem.rd32(base)
    mask = (1 << (k * 8)) - 1
    st.mem.wr32(base, (v << (k * 8)) | (w & mask))


def exec_insn(st, i):
    k = i.k
    op = i.w >> 26
    fn = i.w & 63
    rs, rt, rd, sa = i.s, i.t, i.d, (i.w >> 6) & 31
    imm = i.imm
    a = (st.reg(rs) + imm) & MASK32

    if k in ('NOP', 'DATA'):
        return

    if k == 'MOVE':
        # fn 37 (or rd,rs,$0) es una operacion de 32 bits con extension de
        # signo; fn 44/45 (daddu/dadd rd,rs,$0) copia los 64 bits.
        if (i.w & 63) == 37:
            st.set(rd, sext32(st.reg(i.s)))
        else:
            st.set(rd, st.reg(i.s))
        return
    if k == 'BIT':
        x = (st.reg(rs) & MASK32, st.reg(rt) & MASK32)
        if i.x == 36:
            st.set(rd, sext32(x[0] & x[1]))
        elif i.x == 37:
            st.set(rd, sext32(x[0] | x[1]))
        elif i.x == 38:
            st.set(rd, sext32(x[0] ^ x[1]))
        elif i.x == 39:
            st.set(rd, sext32(~(x[0] | x[1])))
        else:
            raise Unsupported(i.a, i.w, 'BIT fn=%d' % i.x)
        return
    if k == 'BITI':
        if i.x == 12:
            st.set(rt, sext32(st.reg(rs) & i.imm))
        elif i.x == 13:
            st.set(rt, sext32(st.reg(rs) | i.imm))
        elif i.x == 14:
            st.set(rt, sext32(st.reg(rs) ^ i.imm))
        else:
            raise Unsupported(i.a, i.w, 'BITI op=%d' % i.x)
        return
    if k == 'CMP':
        if i.x == 42:
            st.set(rd, 1 if s64(st.reg(rs)) < s64(st.reg(rt)) else 0)
        elif i.x == 43:
            st.set(rd, 1 if st.reg(rs) < st.reg(rt) else 0)
        else:
            raise Unsupported(i.a, i.w, 'CMP fn=%d' % i.x)
        return
    if k == 'CMPI':
        if i.x == 10:
            st.set(rt, 1 if s64(st.reg(rs)) < imm else 0)
        elif i.x == 11:
            st.set(rt, 1 if st.reg(rs) < (imm & MASK64) else 0)
        else:
            raise Unsupported(i.a, i.w, 'CMPI op=%d' % i.x)
        return
    if k == 'MOVC':
        if i.x == 10:      # movz
            if st.reg(rt) == 0:
                st.set(rd, st.reg(rs))
        elif i.x == 11:    # movn
            if st.reg(rt) != 0:
                st.set(rd, st.reg(rs))
        else:
            raise Unsupported(i.a, i.w, 'MOVC fn=%d' % i.x)
        return
    if k == 'DSHI':
        v = st.reg(rt)
        sh = i.imm
        if i.x == 56:
            st.set(rd, v << sh)
        elif i.x == 58:
            st.set(rd, v >> sh)
        elif i.x == 59:
            st.set(rd, s64(v) >> sh)
        elif i.x == 60:
            st.set(rd, v << (sh + 32))
        elif i.x == 62:
            st.set(rd, v >> (sh + 32))
        elif i.x == 63:
            st.set(rd, s64(v) >> (sh + 32))
        else:
            raise Unsupported(i.a, i.w, 'DSHI fn=%d' % i.x)
        return
    if k == 'DSHV':
        v = st.reg(rt)
        sh = st.reg(rs) & 63
        if i.x == 20:
            st.set(rd, v << sh)
        elif i.x == 22:
            st.set(rd, v >> sh)
        elif i.x == 23:
            st.set(rd, s64(v) >> sh)
        else:
            raise Unsupported(i.a, i.w, 'DSHV fn=%d' % i.x)
        return
    if k in ('DADD', 'DADDI'):
        if k == 'DADD':
            x, y = st.reg(rs), st.reg(rt)
            st.set(rd, x - y if i.x else x + y)
        else:
            st.set(rt, st.reg(rs) + imm)
        return
    if k == 'MULT':
        x, y = s32(st.reg(rs)), s32(st.reg(rt))
        p = (x * y) if (i.w & 63) == 24 else ((x & MASK32) * (y & MASK32))
        st.lo, st.hi = sext32(p & MASK32), sext32((p >> 32) & MASK32)
        if rd:
            st.set(rd, st.lo)
        return
    if k == 'MULT1':
        if i.x in (26, 27):
            x, y = s32(st.reg(rs)), s32(st.reg(rt))
            if y == 0:
                st.lo1 = 0xffffffffffffffff if (i.x == 27 or x >= 0) else 0
                st.hi1 = sext32(x)
            elif i.x == 26:
                q, r = trunc_div(x, y), x - trunc_div(x, y) * y
                st.lo1, st.hi1 = sext32(q), sext32(r)
            else:
                ux, uy = st.reg(rs) & MASK32, st.reg(rt) & MASK32
                st.lo1, st.hi1 = sext32(ux // uy), sext32(ux % uy)
            return
        x, y = s32(st.reg(rs)), s32(st.reg(rt))
        p = (x * y) if i.x == 24 else ((x & MASK32) * (y & MASK32))
        st.lo1, st.hi1 = sext32(p & MASK32), sext32((p >> 32) & MASK32)
        if i.x in (24, 25) and rd:
            st.set(rd, st.lo1)
        return
    if k == 'MF1':
        st.set(rd, st.hi1 if i.x == 16 else st.lo1)
        return
    if k in ('LD',):
        if i.x == 'Q':
            st.set(rt, st.mem.rd64(a))
            if rt:
                st.rh[rt] = st.mem.rd64(a + 8)
        else:
            st.set(rt, st.mem.rd64(a))
        return
    if k in ('SD',):
        if i.x == 'Q':
            st.mem.wr64(a, st.reg(rt))
            st.mem.wr64(a + 8, st.rh[rt] if rt else 0)
        else:
            st.mem.wr64(a, st.reg(rt))
        return
    if k == 'ULD':
        st.set(rt, st.mem.rd64(a))
        return
    if k == 'USD':
        st.mem.wr64(a, st.reg(rt))
        return
    if k == 'LWU':
        st.set(rt, st.mem.rd32(a))
        return
    if k == 'FCVTW':
        st.fpr[(i.w >> 6) & 31] = int(s32(f32(from_f32(st.fpr[i.d])))) & MASK32
        return
    if k == 'FACC':
        raise Unsupported(i.a, i.w, 'FACC fn=%d (FPU no soportada aun)' % i.x)

    if k != 'N':
        raise Unsupported(i.a, i.w, k)

    # clase N: opcode y funcion crudos
    if op == 0:
        if i.fuse:
            # fusiones de finish_decode: dsll32+dsra32/dsrl32 -> sll/sra/srl de 32 bits
            v = st.reg(rt) & MASK32
            if i.fuse[0] == 'SLL':
                st.set(rd, sext32(v << i.imm))
            elif i.fuse[0] == 'SRA':
                st.set(rd, sext32(s32(v) >> i.imm))
            elif i.fuse[0] == 'SRL':
                st.set(rd, sext32(v >> i.imm))
            return
        if fn in (0, 2, 3):
            v = st.reg(rt) & MASK32
            if fn == 0:
                st.set(rd, sext32(v << sa))
            elif fn == 2:
                st.set(rd, sext32(v >> sa))
            else:
                st.set(rd, sext32(s32(v) >> sa))
            return
        if fn in (4, 6, 7):
            v = st.reg(rt) & MASK32
            sh = st.reg(rs) & 31
            if fn == 4:
                st.set(rd, sext32(v << sh))
            elif fn == 6:
                st.set(rd, sext32(v >> sh))
            else:
                st.set(rd, sext32(s32(v) >> sh))
            return
        if fn == 13:                      # break
            raise Unsupported(i.a, i.w, 'break')
        if fn == 15:
            return
        if fn == 16:
            st.set(rd, st.hi)
            return
        if fn == 17:
            st.hi = st.reg(rs)
            return
        if fn == 18:
            st.set(rd, st.lo)
            return
        if fn == 19:
            st.lo = st.reg(rs)
            return
        if fn in (24, 25):
            x, y = s32(st.reg(rs)), s32(st.reg(rt))
            p = (x * y) if fn == 24 else ((x & MASK32) * (y & MASK32))
            st.lo, st.hi = sext32(p & MASK32), sext32((p >> 32) & MASK32)
            return
        if fn in (26, 27):
            x, y = s32(st.reg(rs)), s32(st.reg(rt))
            if y == 0:
                st.lo = 0xffffffffffffffff if (fn == 27 or x >= 0) else 0
                st.hi = sext32(x)
            elif fn == 26:
                q, r = trunc_div(x, y), x - trunc_div(x, y) * y
                st.lo, st.hi = sext32(q), sext32(r)
            else:
                ux, uy = st.reg(rs) & MASK32, st.reg(rt) & MASK32
                st.lo, st.hi = sext32(ux // uy), sext32(ux % uy)
            return
        if fn in (32, 33):
            st.set(rd, sext32(st.reg(rs) + st.reg(rt)))
            return
        if fn in (34, 35):
            st.set(rd, sext32(st.reg(rs) - st.reg(rt)))
            return
        if fn in (48, 49, 50, 51, 52, 53, 54):
            return          # traps: se tratan como no-op
        raise Unsupported(i.a, i.w, 'N fn=%d' % fn)

    if op == 8:
        st.set(rt, sext32(st.reg(rs) + imm))
        return
    if op == 9:
        st.set(rt, sext32(st.reg(rs) + imm))
        return
    if op == 15:
        st.set(rt, s32(imm << 16))
        return
    if op in (24, 25):
        st.set(rt, st.reg(rs) + imm)
        return
    if op == 32:
        st.set(rt, sext8(st.mem.rd8(a)))
        return
    if op == 33:
        st.set(rt, sext16(st.mem.rd16(a)))
        return
    if op == 35:
        st.set(rt, sext32(st.mem.rd32(a)))
        return
    if op == 36:
        st.set(rt, st.mem.rd8(a))
        return
    if op == 37:
        st.set(rt, st.mem.rd16(a))
        return
    if op == 34:
        _lwl(st, rt, a)
        return
    if op == 38:
        _lwr(st, rt, a)
        return
    if op == 40:
        st.mem.wr8(a, st.reg(rt))
        return
    if op == 41:
        st.mem.wr16(a, st.reg(rt))
        return
    if op == 43:
        st.mem.wr32(a, st.reg(rt))
        return
    if op == 42:
        _swl(st, rt, a)
        return
    if op == 46:
        _swr(st, rt, a)
        return
    if op == 47:        # cache
        return
    if op == 49:
        st.fpr[rt] = st.mem.rd32(a)
        return
    if op == 57:
        st.mem.wr32(a, st.fpr[rt])
        return
    if op == 16:        # COP0: solo eret/di/ei que upstream trata como NOP
        return
    if op == 17:
        fmt = rs
        if fmt == 0:
            st.set(rt, sext32(st.fpr[rd]))
            return
        if fmt == 2:
            st.set(rt, st.fcr31)
            return
        if fmt == 4:
            st.fpr[rd] = st.reg(rt) & MASK32
            return
        if fmt == 6:
            st.fcr31 = st.reg(rt) & MASK32
            return
        raise Unsupported(i.a, i.w, 'COP1 fmt=%d' % fmt)

    raise Unsupported(i.a, i.w, 'N op=%d' % op)


# --- flujo de control ------------------------------------------------------

BRANCH = ('BR', 'BC1', 'J', 'JAL', 'JR', 'JALR')


def _cond(st, i):
    x = i.x
    if x == 'beq':
        return st.reg(i.s) == st.reg(i.t)
    if x == 'bne':
        return st.reg(i.s) != st.reg(i.t)
    if x == 'blez':
        return s64(st.reg(i.s)) <= 0
    if x == 'bgtz':
        return s64(st.reg(i.s)) > 0
    if x == 'bltz':
        return s64(st.reg(i.s)) < 0
    if x == 'bgez':
        return s64(st.reg(i.s)) >= 0
    if x == 'bc1f':
        return not st.cc
    if x == 'bc1t':
        return bool(st.cc)
    raise Unsupported(i.a, i.w, 'rama %s' % x)


def run(func, st, max_steps=200000, enter_calls=False):
    """Ejecuta `func` desde su entrada.

    Devuelve 'return' al salir por JR $ra o por el final de la funcion,
    'call' si encuentra una llamada y `enter_calls` es False, y 'tail' si
    salta fuera con J. `max_steps` evita bucles infinitos.
    """
    ins = {i.a: i for i in func.ins if i.k != 'DATA'}
    pc = func.a
    st.pc = pc
    steps = 0
    while True:
        if pc < func.a or pc >= func.end:
            return 'return'
        i = ins.get(pc)
        if i is None:
            raise Unsupported(pc, None, 'direccion sin instruccion')
        steps += 1
        st.steps = steps
        if steps > max_steps:
            raise StepLimit('%08x: mas de %d pasos' % (func.a, max_steps))
        st.pc = pc

        if i.k not in BRANCH:
            exec_insn(st, i)
            pc += 4
            continue

        d = ins.get(pc + 4)
        if d is None:
            raise Unsupported(pc, i.w, 'delay slot ausente')

        if i.k in ('BR', 'BC1'):
            taken = _cond(st, i)
            if taken:
                exec_insn(st, d)
                pc = i.tgt
            elif i.lik:
                pc += 8                      # delay slot anulado
            else:
                exec_insn(st, d)
                pc += 8
            continue

        if i.k == 'J':
            if func.a <= i.tgt < func.end:
                exec_insn(st, d)
                pc = i.tgt
            else:
                exec_insn(st, d)
                return 'tail'
            continue

        if i.k == 'JAL':
            st.set(31, pc + 8)
            exec_insn(st, d)
            if func.a <= i.tgt < func.end:
                pc = i.tgt
                continue
            if enter_calls:
                return ('call', i.tgt)
            return 'call'

        if i.k == 'JR':
            tgt = st.reg(i.s) & MASK32
            if i.s == 31 and not (func.a <= tgt < func.end):
                exec_insn(st, d)
                return 'return'
            exec_insn(st, d)
            if not (func.a <= tgt < func.end):
                return ('indirect', tgt) if enter_calls else 'indirect'
            pc = tgt
            continue

        if i.k == 'JALR':
            tgt = st.reg(i.s) & MASK32
            st.set(i.d, pc + 8)
            exec_insn(st, d)
            if not (func.a <= tgt < func.end):
                return ('indirect', tgt) if enter_calls else 'indirect'
            pc = tgt
            continue

        raise Unsupported(pc, i.w, 'rama %s' % i.k)
