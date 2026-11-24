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
        out.append('setreg(%d, %s);' % (n, expr))


def _sp_note(out, i):
    if (i.wrs >> 29) & 1:
        out.append('plat_sp_note(0x%08x, r[29]);' % i.a)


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
            _wr(out, rd, _rd(i.s))      # or rd,rs,$0: copia de 64 bits
        else:
            _wr(out, rd, _rd(i.s))
        return
    if k == 'BIT':
        # and/or/xor/nor son logicas de 64 bits en el EE (no tocan solo los 32 bajos)
        a, b = _rd(rs), _rd(rt)
        e = {36: '%s & %s', 37: '%s | %s', 38: '%s ^ %s', 39: '~(%s | %s)'}[i.x]
        _wr(out, rd, e % (a, b))
        return
    if k == 'BITI':
        e = {12: '%s & %s', 13: '%s | %s', 14: '%s ^ %s'}[i.x]
        _wr(out, rt, e % (_rd(rs), _u(i.imm & 0xffff)))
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
            out.append('setreg(%d, rd64(%s));' % (rt, _a(i)))
            out.append('rh[%d] = rd64(%s);' % (rt, _a(i) + '+8'))
        else:
            _wr(out, rt, 'rd64(%s)' % _a(i))
        return
    if k == 'SD':
        out.append('wr64(%s, %s);' % (_a(i), _rd(rt)))
        if i.x == 'Q':
            out.append('wr64(%s+8, rh[%d]);' % (_a(i), rt))
        return

    if k == 'FCVTW':
        # cvt.w.s fd, fs : fuente fs = i.d (bits 15-11), destino fd = bits 10-6
        out.append('fpr[%d] = (uint32_t)(int32_t)ff(fpr[%d]);' % ((w >> 6) & 31, i.d))
        return
    if k == 'FACC':
        fs, ft, fd = i.d, i.t, (w >> 6) & 31
        A = 'fpr[%d]' % fs
        B = 'fpr[%d]' % ft
        D = 'fpr[%d]' % fd
        if i.x == 4:
            out.append('%s = fb(sqrtf(fabsf(ff(%s))));' % (D, B))
        elif i.x == 22:
            out.append('%s = fb(ff(%s) / sqrtf(fabsf(ff(%s))));' % (D, A, B))
        elif i.x in (24, 25, 26):            # adda.s / suba.s / mula.s: solo escriben ACC
            opn = {24: '+', 25: '-', 26: '*'}[i.x]
            out.append('facc[0] = fb(ff(%s) %s ff(%s));' % (A, opn, B))
        elif i.x in (28, 29):                # madd.s / msub.s: fd = ACC +/- fs*ft (ACC no cambia)
            opn = '+' if i.x == 28 else '-'
            out.append('%s = fb(ff(facc[0]) %s (ff(%s) * ff(%s)));' % (D, opn, A, B))
        elif i.x in (30, 31):                # madda.s / msuba.s: ACC = ACC +/- fs*ft
            opn = '+' if i.x == 30 else '-'
            out.append('facc[0] = fb(ff(facc[0]) %s (ff(%s) * ff(%s)));' % (opn, A, B))
        else:
            raise UnsupportedC('FACC fn=%d en %08x' % (i.x, i.a))
        return

    if k != 'N':
        raise UnsupportedC('clase %s en %08x' % (k, i.a))

    if op == 0:
        if i.fuse:
            v = '(uint32_t)%s' % _rd(rt)
            e = {'SLL': 'gse32(%s << %d)' % (v, i.imm),
                 'SRA': 'gse32((uint32_t)((int32_t)%s >> %d))' % (v, i.imm),
                 'SRL': 'gse32(%s >> %d)' % (v, i.imm)}[i.fuse[0]]
            _wr(out, rd, e)
            return
        if fn in (0, 2, 3):
            v = '(uint32_t)%s' % _rd(rt)
            if fn == 0:
                e = 'gse32(%s << %d)' % (v, sa)
            elif fn == 2:
                e = 'gse32(%s >> %d)' % (v, sa)
            else:
                e = 'gse32((uint32_t)((int32_t)%s >> %d))' % (v, sa)
            _wr(out, rd, e)
            return
        if fn in (4, 6, 7):
            v = '(uint32_t)%s' % _rd(rt)
            sh = '((uint32_t)%s & 31)' % _rd(rs)
            if fn == 4:
                e = 'gse32(%s << %s)' % (v, sh)
            elif fn == 6:
                e = 'gse32(%s >> %s)' % (v, sh)
            else:
                e = 'gse32((uint32_t)((int32_t)%s >> %s))' % (v, sh)
            _wr(out, rd, e)
            return
        if fn == 13:
            out.append('/* break */')
            return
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
            _wr(out, rd, 'gse32((uint32_t)%s + (uint32_t)%s)' % (_rd(rs), _rd(rt)))
            return
        if fn in (34, 35):
            _wr(out, rd, 'gse32((uint32_t)%s - (uint32_t)%s)' % (_rd(rs), _rd(rt)))
            return
        if fn in (36, 37, 38, 39):
            # solo llega aqui si decode no lo clasifico como BIT/MOVE
            a, b = _rd(rs), _rd(rt)
            e = {36: '%s & %s', 37: '%s | %s', 38: '%s ^ %s', 39: '~(%s | %s)'}[fn]
            _wr(out, rd, e % (a, b))
            return
        if fn in (48, 49, 50, 51, 52, 53, 54):
            return
        raise UnsupportedC('N fn=%d en %08x' % (fn, i.a))

    if op == 8 or op == 9:
        _wr(out, rt, 'gse32((uint32_t)%s + %s)' % (_rd(rs), _u(imm & 0xffffffff)))
        return
    if op == 15:
        _wr(out, rt, 'gse32(%s)' % _u((imm & 0xffff) << 16))
        return
    if op in (24, 25):
        _wr(out, rt, '%s + %s' % (_rd(rs), _u(imm & MASK64)))
        return
    if op == 32:
        _wr(out, rt, 'gse8(rd8(%s))' % _a(i))
        return
    if op == 33:
        _wr(out, rt, 'gse16(rd16(%s))' % _a(i))
        return
    if op == 35:
        _wr(out, rt, 'gse32(rd32(%s))' % _a(i))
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
    if op == 49:
        out.append('fpr[%d] = rd32(%s);' % (rt, _a(i)))
        return
    if op == 57:
        out.append('wr32(%s, fpr[%d]);' % (_a(i), rt))
        return
    if op == 17:
        fmt = rs
        if fmt == 0:                     # mfc1
            _wr(out, rt, 'gse32(fpr[%d])' % rd)
            return
        if fmt == 2:                     # cfc1
            _wr(out, rt, 'fcr31')
            return
        if fmt == 4:                     # mtc1
            out.append('fpr[%d] = (uint32_t)%s;' % (rd, _rd(rt)))
            return
        if fmt == 6:                     # ctc1
            out.append('fcr31 = (uint32_t)%s;' % _rd(rt))
            return
        if fmt == 16:
            fs, ft, fd = i.d, i.t, (w >> 6) & 31
            if 48 <= fn <= 63:
                out.append('fpu_cmp(%d, fpr[%d], fpr[%d]);' % (fn, fs, ft))
                return
            if fn == 0:                  # add.s
                out.append('fpr[%d] = fb(ff(fpr[%d]) + ff(fpr[%d]));' % (fd, fs, ft))
                return
            if fn == 1:                  # sub.s
                out.append('fpr[%d] = fb(ff(fpr[%d]) - ff(fpr[%d]));' % (fd, fs, ft))
                return
            if fn == 2:                  # mul.s
                out.append('fpr[%d] = fb(ff(fpr[%d]) * ff(fpr[%d]));' % (fd, fs, ft))
                return
            if fn == 3:                  # div.s
                out.append('fpr[%d] = fb(ff(fpr[%d]) / ff(fpr[%d]));' % (fd, fs, ft))
                return
            if fn == 5:                  # abs.s
                out.append('fpr[%d] = fpr[%d] & 0x7fffffffu;' % (fd, fs))
                return
            if fn == 6:                  # mov.s (f0 es un registro real, no hay registro cero en el FPU)
                out.append('fpr[%d] = fpr[%d];' % (fd, fs))
                return
            if fn == 7:                  # neg.s
                out.append('fpr[%d] = fpr[%d] ^ 0x80000000u;' % (fd, fs))
                return
            if fn == 13:                 # trunc.w.s
                out.append('fpr[%d] = (uint32_t)(int32_t)ff(fpr[%d]);' % (fd, fs))
                return
            raise UnsupportedC('COP1 fmt16 fn=%d en %08x' % (fn, i.a))
        if fmt == 20 and fn == 32:       # cvt.s.w
            fs, fd = i.d, (w >> 6) & 31
            out.append('fpr[%d] = fb((float)(int32_t)fpr[%d]);' % (fd, fs))
            return
        raise UnsupportedC('COP1 fmt=%d en %08x' % (fmt, i.a))
    raise UnsupportedC('N op=%d en %08x' % (op, i.a))


def _branch_cond(i):
    if i.k == 'BC1':
        return 'cc' if i.x == 'bc1t' else '!cc'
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


def emit_function(f, name='run', static=True, fallthrough=0):
    ins = f.ins
    delay = _delay_addrs(f)
    for i in ins:
        if i.k in ('BR', 'BC1') and getattr(i, 'tgt', None) in delay:
            raise UnsupportedC('rama a un delay slot en %08x' % i.a)

    indirect = any(i.k == 'JR' and i.s != 31 for i in ins)
    out = ['%svoid %s(void)' % ('static ' if static else '', name), '{',
           'uint64_t ztmp = 0;', 'uint32_t jt = 0;',
           'plat_check_sp(0x%08x);' % f.a]
    if f.name == 'flFlip':
        out.append('plat_frame();')
    if indirect:
        out.append('static const struct { uint32_t a; void *l; } jtab[] = {')
        for q in ins:
            if q.a not in delay:
                out.append('  { 0x%08x, &&L%08x },' % (q.a, q.a))
        out.append('};')
    out.append('goto L%08x;' % f.a)
    j = 0
    n = len(ins)
    while j < n:
        i = ins[j]
        if i.a in delay:
            j += 1
            continue
        out.append('L%08x:' % i.a)
        if i.k in ('BR', 'BC1'):
            d = ins[j + 1]
            dlines = []
            emit_insn(d, dlines)
            _sp_note(dlines, d)
            out.append('if (%s) {' % _branch_cond(i))
            out += dlines
            if f.a <= i.tgt <= f.end:
                out.append('goto L%08x;' % i.tgt)
            else:
                out.append('guest_call(%s);' % _u(i.tgt))
                out.append('return;')
            out.append('}')
            if not i.lik:
                out += dlines
            out.append('goto L%08x;' % (i.a + 8))
            j += 2
            continue
        if i.k in ('J', 'JAL'):
            d = ins[j + 1]
            dlines = []
            emit_insn(d, dlines)
            if i.k == 'JAL':
                out.append('setreg(31, %s);' % _u(i.a + 8))
            _sp_note(dlines, d)
            out += dlines
            if i.k == 'JAL' and i.tgt == f.a:
                # `jal` a la propia funcion = llamada recursiva (p. ej. el
                # recorrido de un arbol).  Un `goto` reejecutaria el prologo y
                # dejaria $sp sin restaurar: se emite una llamada real y se
                # sigue en $ra.
                out.append('guest_call(%s);' % _u(i.tgt))
                out.append('goto L%08x;' % (i.a + 8))
            elif f.a <= i.tgt <= f.end and i.tgt != f.end:
                # llamada/salto local (el retorno por $ra no se modela)
                out.append('goto L%08x;' % i.tgt)
            else:
                out.append('guest_call(%s);' % _u(i.tgt))
                out.append('return;' if i.k == 'J' else 'goto L%08x;' % (i.a + 8))
            j += 2
            continue
        if i.k == 'JALR':
            d = ins[j + 1]
            out.append('jt = (uint32_t)%s;' % _rd(i.s))
            if i.d:
                out.append('%s = %s;' % (_rd(i.d), _u(i.a + 8)))
            emit_insn(d, out)
            _sp_note(out, d)
            out.append('guest_call(jt);')
            out.append('goto L%08x;' % (i.a + 8))
            j += 2
            continue
        if i.k == 'JR':
            d = ins[j + 1]
            if i.s == 31:
                emit_insn(d, out)
                _sp_note(out, d)
                out.append('plat_ret_pc(0x%08x);' % i.a)
                out.append('return;')
            else:
                out.append('jt = (uint32_t)%s;' % _rd(i.s))
                emit_insn(d, out)
                _sp_note(out, d)
                if indirect:
                    out.append('for (unsigned q = 0; q < sizeof(jtab)/sizeof(jtab[0]); q++)')
                    out.append('  if (jtab[q].a == jt) goto *jtab[q].l;')
                out.append('guest_call(jt);')
                out.append('return;')
            j += 2
            continue
        emit_insn(i, out)
        _sp_note(out, i)
        if j + 1 < n:
            out.append('goto L%08x;' % ins[j + 1].a)
        else:
            out.append('goto L%08x;' % f.end)
        j += 1
    out.append('L%08x:' % f.end)
    if fallthrough:
        out.append('guest_call(%s);' % _u(fallthrough))
    out.append('return;')
    out.append('r[0] = 0; rh[0] = 0;')
    out.append('}')
    return '\n'.join(out) + '\n'
