#!/usr/bin/env python3
"""Pruebas unitarias del interprete de referencia (tarea 1.2).

Sin dependencias: python3 tests/ref/test_ref.py
Cada prueba construye palabras R5900 reales, las decodifica con el frontend
del port y comprueba el estado resultante.
"""
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'ps3', 'frontend'))
sys.path.insert(0, HERE)

from frontend import decode          # noqa: E402
import r5900_ref as ref              # noqa: E402

MASK64 = ref.MASK64
MASK32 = ref.MASK32


def R(fn, rs=0, rt=0, rd=0, sa=0):
    return (rs << 21) | (rt << 16) | (rd << 11) | (sa << 6) | fn


def I(op, rs=0, rt=0, imm=0):
    return (op << 26) | (rs << 21) | (rt << 16) | (imm & 0xffff)


def J(op, tgt):
    return (op << 26) | ((tgt >> 2) & 0x3ffffff)


def mkstate(words, base=0x1000, memsize=0x10000):
    return ref.State(ref.GuestMemory(0, memsize))


def ins(base, words):
    out = []
    for n, w in enumerate(words):
        i = decode(base + 4 * n, w)
        if i.k in ('BR', 'BC1'):
            i.tgt = i.a + 4 + (i.imm << 2)
        elif i.k in ('J', 'JAL'):
            i.tgt = (i.a & 0xf0000000) | ((w & 0x3ffffff) << 2)
        out.append(i)
    return out


def fn(words, base=0x1000):
    f = types.SimpleNamespace()
    f.a = base
    f.end = base + 4 * len(words)
    f.ins = ins(base, words)
    f.bad = False
    f.hle = False
    return f


def check(name, got, want):
    if got != want:
        raise AssertionError('%s: got %016x, want %016x' % (name, got, want))


def test_arithmetic():
    st = mkstate([])
    st.r[1] = 0x80000000
    ref.exec_insn(st, decode(0, R(0, rt=1, rd=2, sa=1)))          # sll
    check('sll/sign', st.r[2], 0)
    st.r[1] = 0x80000000
    ref.exec_insn(st, decode(0, R(2, rt=1, rd=2, sa=1)))          # srl
    check('srl/sign', st.r[2], 0x40000000)
    st.r[1] = 0x80000000
    ref.exec_insn(st, decode(0, R(3, rt=1, rd=2, sa=1)))          # sra
    check('sra/sign', st.r[2], 0xffffffffc0000000)
    st.r[1] = 0
    st.r[2] = 0
    ref.exec_insn(st, decode(0, I(9, 1, 2, -1)))                  # addiu
    check('addiu/sign', st.r[2], MASK64)
    st.r[1] = 0x7fffffff
    ref.exec_insn(st, decode(0, I(9, 1, 3, 1)))                   # addiu overflow wrap
    check('addiu/wrap32', st.r[3], 0xffffffff80000000)
    st.r[1] = 0x100000001
    ref.exec_insn(st, decode(0, I(9, 1, 4, 0)))                   # addiu trunca a 32
    check('addiu/trunc', st.r[4], 1)
    st.r[1] = 0xdeadbeef
    st.r[2] = 3
    ref.exec_insn(st, decode(0, I(24, 1, 3, -4)))                 # daddiu 64 bits
    check('daddiu', st.r[3], (0xdeadbeef - 4) & MASK64)


def test_logic_and_moves():
    st = mkstate([])
    st.r[1] = 0x100000001
    ref.exec_insn(st, decode(0, R(37, rs=1, rd=2)))               # or rd,rs,$0
    check('or-move/sext32', st.r[2], 1)
    st.r[1] = 0x100000001
    ref.exec_insn(st, decode(0, R(45, rs=1, rd=3)))               # daddu rd,rs,$0
    check('daddu-move/64', st.r[3], 0x100000001)
    st.r[1] = 0
    ref.exec_insn(st, decode(0, I(13, 1, 2, 0x8000)))             # ori
    check('ori', st.r[2], 0x8000)
    st.r[1] = 0xffffffff80000000
    ref.exec_insn(st, decode(0, I(14, 1, 3, 0)))                  # xori
    check('xori/sign', st.r[3], 0xffffffff80000000)
    st.r[1] = 0x1234567812345678
    st.r[2] = 0xffff0000ffff0000
    ref.exec_insn(st, decode(0, R(36, 1, 2, 3)))                  # and
    check('and/sext32', st.r[3], 0x12340000)
    st.r[1] = 0x100000000
    ref.exec_insn(st, decode(0, I(11, 1, 4, -1)))                 # sltiu
    check('sltiu/imm64', st.r[4], 1)
    st.r[1] = 0xffffffffffffffff
    ref.exec_insn(st, decode(0, I(11, 1, 5, -1)))                 # sltiu iguales
    check('sltiu/igual', st.r[5], 0)


def test_mult_div():
    st = mkstate([])
    st.r[1], st.r[2] = (-2) & MASK64, 3
    ref.exec_insn(st, decode(0, R(24, 1, 2, 3)))                  # mult rd,rs,rt
    check('mult/lo', st.r[3], 0xfffffffffffffffa)
    check('mult/hi', st.hi, 0xffffffffffffffff)
    st.r[1], st.r[2] = (-7) & MASK64, 2
    ref.exec_insn(st, decode(0, R(26, 1, 2)))                     # div
    check('div/lo', st.lo, (-3) & MASK64)
    check('div/hi', st.hi, (-1) & MASK64)
    st.r[1], st.r[2] = 5, 7
    ref.exec_insn(st, decode(0, R(26, 1, 2)))                     # divu
    check('divu/lo', st.lo, 0)
    check('divu/hi', st.hi, 5)


def test_memory_and_unaligned():
    st = mkstate([])
    st.mem.m[0:8] = bytes([0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11])
    ref.exec_insn(st, decode(0, I(34, 0, 1, 3)))                  # lwl r1,3(0)
    ref.exec_insn(st, decode(0, I(38, 0, 1, 0)))                  # lwr r1,0(0)
    check('lwl+lwr', st.r[1], 0x0000000055667788)
    st.mem.m[0x20:0x28] = bytes(range(8))
    ref.exec_insn(st, decode(0, I(35, 0, 2, 0x20)))               # lw
    check('lw', st.r[2], 0x03020100)
    ref.exec_insn(st, decode(0, I(32, 0, 3, 0x27)))               # lb
    check('lb', st.r[3], 7)
    ref.exec_insn(st, decode(0, I(36, 0, 4, 0x27)))               # lbu
    check('lbu', st.r[4], 7)
    st.mem.m[0x28:0x2a] = bytes([0xfe, 0xff])
    ref.exec_insn(st, decode(0, I(33, 0, 5, 0x28)))               # lh
    check('lh', st.r[5], (-2) & MASK64)
    ref.exec_insn(st, decode(0, I(37, 0, 6, 0x28)))               # lhu
    check('lhu', st.r[6], 0xfffe)
    st.r[7] = 0x1122334455667788
    ref.exec_insn(st, decode(0, I(63, 0, 7, 0x30)))               # sd
    check('sd', st.mem.rd64(0x30), 0x1122334455667788)
    ref.exec_insn(st, decode(0, I(55, 0, 8, 0x30)))               # ld
    check('ld', st.r[8], 0x1122334455667788)
    st.r[9], st.r[10] = 0x1111111122222222, 0x3333333344444444
    ref.exec_insn(st, decode(0, I(31, 0, 9, 0x40)))               # sq
    check('sq/lo', st.mem.rd64(0x40), 0x1111111122222222)
    check('sq/hi', st.mem.rd64(0x48), 0x3333333344444444)
    st.r[11] = st.r[12] = 0
    ref.exec_insn(st, decode(0, I(30, 0, 11, 0x40)))              # lq
    check('lq/lo', st.r[11], 0x1111111122222222)
    check('lq/hi', st.r[12], 0x3333333344444444)


def test_control_flow():
    # addiu r1,0,1 ; beq r0,r0,L ; addiu r2,0,2 ; L: addiu r3,0,3 ; jr ra ; nop
    base = 0x1000
    words = [I(9, 0, 1, 1), I(4, 0, 0, 1), I(9, 0, 2, 2), I(9, 0, 3, 3), R(8, rs=31), 0]
    f = fn(words)
    st = mkstate([])
    st.r[31] = 0xdeadbe00
    r = ref.run(f, st)
    check('branch/delay', st.r[2], 2)
    check('branch/taken', st.r[3], 3)
    check('branch/ret', r == 'return', True)

    # beql no tomada: el delay slot (addiu r2,0,9) no se ejecuta
    words = [I(20, 0, 1, 1), I(9, 0, 2, 9), I(9, 0, 3, 3), R(8, rs=31), 0]
    f = fn(words)
    st = mkstate([])
    st.r[1] = 1
    st.r[31] = 0xdeadbe00
    ref.run(f, st)
    check('likely/anulado', st.r[2], 0)
    check('likely/sigue', st.r[3], 3)

    # beql tomada: el delay slot si se ejecuta
    words = [I(20, 0, 0, 2), I(9, 0, 2, 9), I(9, 0, 3, 3), R(8, rs=31), 0]
    f = fn(words)
    st = mkstate([])
    st.r[31] = 0xdeadbe00
    ref.run(f, st)
    check('likely/tomada/delay', st.r[2], 9)
    check('likely/salto', st.r[3], 0)


def test_unsupported():
    st = mkstate([])
    try:
        ref.run(fn([0x48000000], base=0x1234), st)
    except ref.Unsupported as e:
        assert '00001234' in str(e), str(e)
        assert e.word == 0x48000000
    else:
        raise AssertionError('0x48000000 no produjo Unsupported')


def main():
    tests = [v for k, v in sorted(globals().items()) if k.startswith('test_')]
    bad = 0
    for t in tests:
        try:
            t()
            print('ok    %s' % t.__name__)
        except Exception as e:
            bad += 1
            print('FALLA %s: %s' % (t.__name__, e))
    print('%d/%d pruebas' % (len(tests) - bad, len(tests)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
