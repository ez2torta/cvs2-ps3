#!/usr/bin/env python3
"""Backend C de validacion (tarea 1.5).

Emite una funcion C por funcion del guest, con registros de 64 bits y la
memoria del guest detras de los helpers de `tests/ref/c_runtime.h`.
No es el backend de produccion (ver ADR 0002): sirve para difftest en x86 y
para fijar la semantica antes de escribir PPC64.

Solo cubre el subconjunto entero que usa `tests/ref/smoke.py`; cualquier
instruccion fuera de el lanza `UnsupportedC`.
"""

MASK64 = 0xffffffffffffffff
BRANCH = ('BR', 'J', 'JAL', 'JR', 'JALR', 'BC1')


class UnsupportedC(Exception):
    pass


def _u(v):
    return 'UINT64_C(0x%x)' % (v & MASK64)


def _a(i):
    return 'ADDR(%d,%d)' % (i.s, i.imm)


def _wr(out, n, expr):
    if n:
        out.append('r[%d] = %s;' % (n, expr))


def _rd(n):
    return 'r[%d]' % n


def _delay_addrs(f):
    ins = f.ins
    ds = set()
    for j, i in enumerate(ins):
        if i.k in BRANCH:
            if j + 1 >= len(ins):
                raise UnsupportedC('rama sin delay slot en %08x' % i.a)
            ds.add(ins[j + 1].a)
    return ds


def emit_insn(i, out):
    k = i.k
    w = i.w
    op = w >> 26
    fn = w & 63
    rs, rt, rd, sa = i.s, i.t, i.d, (w >> 6) & 31
    imm = i.imm

    if k in ('NOP', 'DATA'):
        return
    if k == 'MOVE':
        if fn == 37:
            _wr(out, rd, 's32((uint32_t)%s)' % _rd(i.s))
        else:
            _wr(out, rd, _rd(i.s))
        return
    if k == 'BIT':
        a, b = '(uint32_t)%s' % _rd(rs), '(uint32_t)%s' % _rd(rt)
        e = {36: '%s & %s', 37: '%s | %s', 38: '%s ^ %s', 39: '~(%s | %s)'}[i.x]
        _wr(out, rd, 's32(%s)' % (e % (a, b)))
        return
    if k == 'BITI':
        e = {12: '(uint32_t)%s & %s', 13: '(uint32_t)%s | %s', 14: '(uint32_t)%s ^ %s'}[i.x]
        _wr(out, rt, 's32(%s)' % (e % (_rd(rs), _u(i.imm & 0xffff))))
        return
    if k == 'CMP':
        if i.x == 42:
            _wr(out, rd, '((int64_t)%s < (int64_t)%s)' % (_rd(rs), _rd(rt)))
        else:
            _wr(out, rd, '(%s < %s)' % (_rd(rs), _rd(rt)))
        return
    if k == 'CMPI':
        if i.x == 10:
            _wr(out, rt, '((int64_t)%s < (int64_t)%d)' % (_rd(rs), imm))
        else:
            _wr(out, rt, '(%s < %s)' % (_rd(rs), _u(imm & MASK64)))
        return
    if k == 'MOVC':
        cond = '== 0' if i.x == 10 else '!= 0'
        out.append('if (%s %s) %s = %s;' % (_rd(rt), cond, _rd(rd), _rd(rs)))
        return
    if k == 'DSHI':
        e = {
            56: '%s << %d' % (_rd(rt), sa),
            58: '%s >> %d' % (_rd(rt), sa),
            59: '(uint64_t)((int64_t)%s >> %d)' % (_rd(rt), sa),
            60: '%s << %d' % (_rd(rt), sa + 32),
            62: '%s >> %d' % (_rd(rt), sa + 32),
            63: '(uint64_t)((int64_t)%s >> %d)' % (_rd(rt), sa + 32),
        }[i.x]
        if rd:
            out.append('%s = %s;' % (_rd(rd), e))
        return
    if k == 'DSHV':
        sh = '((uint32_t)%s & 63)' % _rd(rs)
        e = {
            20: '%s << %s' % (_rd(rt), sh),
            22: '%s >> %s' % (_rd(rt), sh),
            23: '(uint64_t)((int64_t)%s >> %s)' % (_rd(rt), sh),
        }[i.x]
        if rd:
            out.append('%s = %s;' % (_rd(rd), e))
        return
    if k in ('DADD', 'DADDI'):
        if k == 'DADD':
            e = '%s %s %s' % (_rd(rs), '-' if i.x else '+', _rd(rt))
            _wr(out, rd, e)
        else:
            _wr(out, rt, '%s + %s' % (_rd(rs), _u(imm & MASK64)))
        return
    if k == 'MULT':
        out.append('%s(%s, %s);' % ('multu32' if fn == 25 else 'mult32', _rd(rs), _rd(rt)))
        if rd:
            out.append('%s = lo;' % _rd(rd))
        return
    if k == 'MULT1':
        if i.x in (24, 25):
            out.append('%s(%s, %s);' % ('mult1_32' if i.x == 25 else 'mult1_32', _rd(rs), _rd(rt)))
            if rd:
                out.append('%s = lo1;' % _rd(rd))
        elif i.x == 26:
            out.append('div1_32(%s, %s);' % (_rd(rs), _rd(rt)))
        else:
            out.append('divu1_32(%s, %s);' % (_rd(rs), _rd(rt)))
        return
    if k == 'MF1':
        _wr(out, rd, 'hi1' if i.x == 16 else 'lo1')
        return
    if k == 'LWU':
        _wr(out, rt, 'rd32(%s)' % _a(i))
        return
    if k == 'ULD':
        _wr(out, rt, 'rd64(%s)' % _a(i))
        return
    if k == 'USD':
        out.append('wr64(%s, %s);' % (_a(i), _rd(rt)))
        return
    if k == 'LD':
        if i.x == 'Q':
            _wr(out, rt, 'rd64(%s)' % _a(i))
            n2 = (rt + 1) & 31
            if n2:
                out.append('%s = rd64(%s);' % (_rd(n2), _a(i) + '+8'))
        else:
            _wr(out, rt, 'rd64(%s)' % _a(i))
        return
    if k == 'SD':
        out.append('wr64(%s, %s);' % (_a(i), _rd(rt)))
        if i.x == 'Q':
            out.append('wr64(%s+8, %s);' % (_a(i), _rd((rt + 1) & 31)))
        return

    if k != 'N':
        raise UnsupportedC('clase %s en %08x' % (k, i.a))

    if op == 0:
        if i.fuse:
            v = '(uint32_t)%s' % _rd(rt)
            e = {'SLL': 's32(%s << %d)' % (v, i.imm),
                 'SRA': 's32((uint32_t)((int32_t)%s >> %d))' % (v, i.imm),
                 'SRL': 's32(%s >> %d)' % (v, i.imm)}[i.fuse[0]]
            _wr(out, rd, e)
            return
        if fn in (0, 2, 3):
            v = '(uint32_t)%s' % _rd(rt)
            if fn == 0:
                e = 's32(%s << %d)' % (v, sa)
            elif fn == 2:
                e = 's32(%s >> %d)' % (v, sa)
            else:
                e = 's32((uint32_t)((int32_t)%s >> %d))' % (v, sa)
            _wr(out, rd, e)
            return
        if fn in (4, 6, 7):
            v = '(uint32_t)%s' % _rd(rt)
            sh = '((uint32_t)%s & 31)' % _rd(rs)
            if fn == 4:
                e = 's32(%s << %s)' % (v, sh)
            elif fn == 6:
                e = 's32(%s >> %s)' % (v, sh)
            else:
                e = 's32((uint32_t)((int32_t)%s >> %s))' % (v, sh)
            _wr(out, rd, e)
            return
        if fn == 13:
            raise UnsupportedC('break en %08x' % i.a)
        if fn == 15:
            return
        if fn == 16:
            _wr(out, rd, 'hi')
            return
        if fn == 17:
            out.append('hi = %s;' % _rd(rs))
            return
        if fn == 18:
            _wr(out, rd, 'lo')
            return
        if fn == 19:
            out.append('lo = %s;' % _rd(rs))
            return
        if fn in (24, 25):
            out.append('%s(%s, %s);' % ('multu32' if fn == 25 else 'mult32', _rd(rs), _rd(rt)))
            return
        if fn == 26:
            out.append('div32(%s, %s);' % (_rd(rs), _rd(rt)))
            return
        if fn == 27:
            out.append('divu32(%s, %s);' % (_rd(rs), _rd(rt)))
            return
        if fn in (32, 33):
            _wr(out, rd, 's32((uint32_t)%s + (uint32_t)%s)' % (_rd(rs), _rd(rt)))
            return
        if fn in (34, 35):
            _wr(out, rd, 's32((uint32_t)%s - (uint32_t)%s)' % (_rd(rs), _rd(rt)))
            return
        if fn in (36, 37, 38, 39):
            # solo llega aqui si decode no lo clasifico como BIT/MOVE
            a, b = '(uint32_t)%s' % _rd(rs), '(uint32_t)%s' % _rd(rt)
            e = {36: '%s & %s', 37: '%s | %s', 38: '%s ^ %s', 39: '~(%s | %s)'}[fn]
            _wr(out, rd, 's32(%s)' % (e % (a, b)))
            return
        if fn in (48, 49, 50, 51, 52, 53, 54):
            return
        raise UnsupportedC('N fn=%d en %08x' % (fn, i.a))

    if op == 8 or op == 9:
        _wr(out, rt, 's32((uint32_t)%s + %s)' % (_rd(rs), _u(imm & 0xffffffff)))
        return
    if op == 15:
        _wr(out, rt, 's32(%s)' % _u((imm & 0xffff) << 16))
        return
    if op in (24, 25):
        _wr(out, rt, '%s + %s' % (_rd(rs), _u(imm & MASK64)))
        return
    if op == 32:
        _wr(out, rt, 's8(rd8(%s))' % _a(i))
        return
    if op == 33:
        _wr(out, rt, 's16(rd16(%s))' % _a(i))
        return
    if op == 35:
        _wr(out, rt, 's32(rd32(%s))' % _a(i))
        return
    if op == 36:
        _wr(out, rt, 'rd8(%s)' % _a(i))
        return
    if op == 37:
        _wr(out, rt, 'rd16(%s)' % _a(i))
        return
    if op == 34:
        out.append('lwl(&%s, %s);' % ('ztmp' if rt == 0 else _rd(rt), _a(i)))
        return
    if op == 38:
        out.append('lwr(&%s, %s);' % ('ztmp' if rt == 0 else _rd(rt), _a(i)))
        return
    if op == 40:
        out.append('wr8(%s, (uint32_t)%s);' % (_a(i), _rd(rt)))
        return
    if op == 41:
        out.append('wr16(%s, (uint32_t)%s);' % (_a(i), _rd(rt)))
        return
    if op == 43:
        out.append('wr32(%s, (uint32_t)%s);' % (_a(i), _rd(rt)))
        return
    if op == 42:
        out.append('swl(&%s, %s);' % (_rd(rt), _a(i)))
        return
    if op == 46:
        out.append('swr(&%s, %s);' % (_rd(rt), _a(i)))
        return
    if op == 47:
        return
    raise UnsupportedC('N op=%d en %08x' % (op, i.a))


def _branch_cond(i):
    s = _rd(i.s)
    t = _rd(i.t)
    x = i.x
    return {
        'beq': '%s == %s' % (s, t),
        'bne': '%s != %s' % (s, t),
        'blez': '(int64_t)%s <= 0' % s,
        'bgtz': '(int64_t)%s > 0' % s,
        'bltz': '(int64_t)%s < 0' % s,
        'bgez': '(int64_t)%s >= 0' % s,
    }[x]


def emit_function(f, name='run'):
    ins = f.ins
    delay = _delay_addrs(f)
    for i in ins:
        if i.k in ('BR', 'BC1') and getattr(i, 'tgt', None) in delay:
            raise UnsupportedC('rama a un delay slot en %08x' % i.a)
        if i.k == 'BC1':
            raise UnsupportedC('BC1 en %08x' % i.a)

    out = ['static void %s(void)' % name, '{', 'uint64_t ztmp = 0;', 'goto L%08x;' % f.a]
    j = 0
    n = len(ins)
    while j < n:
        i = ins[j]
        if i.a in delay:
            j += 1
            continue
        out.append('L%08x:' % i.a)
        if i.k in ('BR',):
            d = ins[j + 1]
            dlines = []
            emit_insn(d, dlines)
            out.append('if (%s) {' % _branch_cond(i))
            out += dlines
            out.append('goto L%08x;' % i.tgt)
            out.append('}')
            if not i.lik:
                out += dlines
            out.append('goto L%08x;' % (i.a + 8))
            j += 2
            continue
        if i.k in ('J', 'JAL', 'JALR'):
            raise UnsupportedC('%s en %08x' % (i.k, i.a))
        if i.k == 'JR':
            d = ins[j + 1]
            emit_insn(d, out)
            out.append('return;')
            j += 2
            continue
        emit_insn(i, out)
        if j + 1 < n:
            out.append('goto L%08x;' % ins[j + 1].a)
        else:
            out.append('return;')
        j += 1
    out.append('r[0] = 0;')
    out.append('}')
    return '\n'.join(out) + '\n'
