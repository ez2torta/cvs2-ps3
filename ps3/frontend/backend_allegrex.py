#!/usr/bin/env python3
"""Backend Allegrex: emision de ensamblador PSP.

Extraido de upstream r16 (`tools/recomp.py`, lineas 534-1163) sin cambios
funcionales. Reproduce `baseline/game.S` byte a byte (scripts/check_refactor.sh).
La interfaz que consume el frontend es begin/insn/branch/end.
"""
import sys, os, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout import *

INV = {'beq':'bne','bne':'beq','blez':'bgtz','bgtz':'blez','bltz':'bgez','bgez':'bltz','bc1f':'bc1t','bc1t':'bc1f'}
LOOPS = {9:'addiu',13:'ori',32:'lb',33:'lh',35:'lw',36:'lbu',37:'lhu',40:'sb',41:'sh',43:'sw',49:'lwc1',57:'swc1',
         34:'lwl',38:'lwr',42:'swl',46:'swr'}

class AllegrexBackend:
    # emission
    def L(s, a): return 'L%08x' % a

    def data_target(s, tg, sv):
        return (tg + s.region_shift(sv)) & 0xffffffff

    def dsym(s, tg, sv):
        """symbolic form of a data address"""
        if sv < SPLIT: return 'ps2A%+d' % (tg - CODE_END)
        return 'ps2B%+d' % (tg - SPLIT)

    def offs(s, i, d=0):
        """offset operand of an expanded load / store"""
        r = i.rel
        if r is None: return '%d' % (i.imm + d)
        t, tg, sv = r
        if t == 7:
            off = tg - GP_OLD + GP_DELTA + d
            assert -0x8000 <= off < 0x8000 and sv >= SPLIT, hex(i.a)
            return '%d' % off
        if t == 6: return '%%lo(%s)' % (s.L(tg + d) if sv < CODE_END else s.dsym(tg + d, sv))
        raise Exception('reloc %d on expanded instruction at %x' % (t, i.a))

    def raw_ins(s, i):
        """text of an instruction carrying relocations"""
        w = i.w; r = i.rel
        if r is None: return '.word 0x%08x' % w
        t, tg, sv = r
        op = w >> 26; rs=(w>>21)&31; rt=(w>>16)&31
        if t == 7:
            off = tg - GP_OLD + GP_DELTA
            assert -0x8000 <= off < 0x8000 and sv >= SPLIT, hex(i.a)
            return '.word 0x%08x' % ((w & 0xffff0000) | (off & 0xffff))
        if t == 5:
            if sv < CODE_END and tg is not None: return 'lui $%d,%%hi(%s)' % (rt, s.L(tg))
            if tg is None: tg = (w & 0xffff) << 16; s.warn.append('orphan HI16 at %x' % i.a)
            return 'lui $%d,%%hi(%s)' % (rt, s.dsym(tg, sv))
        if t == 6:
            if sv < CODE_END:
                nm = LOOPS[op]
                if op in (9,13): return '%s $%d,$%d,%%lo(%s)' % (nm, rt, rs, s.L(tg))
                if op in (49,57): return '%s $f%d,%%lo(%s)($%d)' % (nm, rt, s.L(tg), rs)
                return '%s $%d,%%lo(%s)($%d)' % (nm, rt, s.L(tg), rs)
            nm = LOOPS[op]; sy = s.dsym(tg, sv)
            if op in (9,13): return '%s $%d,$%d,%%lo(%s)' % (nm, rt, rs, sy)
            if op in (49,57): return '%s $f%d,%%lo(%s)($%d)' % (nm, rt, sy, rs)
            return '%s $%d,%%lo(%s)($%d)' % (nm, rt, sy, rs)
        raise Exception('reloc %d at %x' % (t, i.a))

    def hi_to(s, f, j, r, dst, out, W=None):
        """upper half of gpr r into dst"""
        if W is None: W = f.stW.get(j, 0)
        if r == 0: out.append('move $%d,$0' % dst)
        elif (W >> r) & 1: out.append('lw $%d,%d($28)' % (dst, UH(r)))
        else: out.append('sra $%d,$%d,31' % (dst, r))

    def sync(s, r, out):
        out.append('sra $1,$%d,31' % r); out.append('sw $1,%d($28)' % UH(r))

    def victims(s, i, n, extra=()):
        used = {i.s, i.t, i.d} | set(extra)
        v = [r for r in (24, 25, 15, 14, 13, 12) if r not in used][:n]
        return v

    def at_liveness(s, f):
        """$at liveness per instruction"""
        ins = f.ins; units = f.units; n = len(units)
        live = [False]*n
        def unit_in(u, succ_live):
            j, hd = units[u]; i = ins[j]
            if i.k == 'DATA': return False
            if (i.rds >> 1) & 1: return True
            if not hd: return False if (i.wrs >> 1) & 1 else succ_live
            d = ins[j+1]
            if (d.rds >> 1) & 1: return True
            if (d.wrs >> 1) & 1 or (i.wrs >> 1) & 1: return False
            return succ_live
        def succ_live(u):
            j, hd = units[u]
            if ins[j].k in ('JAL', 'JALR'): return False
            return any(live[su] for su, kind in f.succ[u] if su is not None)
        ch = True
        while ch:
            ch = False
            for u in range(n-1, -1, -1):
                v = unit_in(u, succ_live(u))
                if v != live[u]: live[u] = v; ch = True
        f.at_live = {}
        for u, (j, hd) in enumerate(units):
            sl = succ_live(u)
            if not hd: f.at_live[j] = sl
            else:
                d = ins[j+1]
                f.at_live[j+1] = sl
                f.at_live[j] = bool((d.rds >> 1) & 1) or (sl and not (d.wrs >> 1) & 1)

    def xl(s, f, j):
        """xl0 + fix-up for 64-bit accesses based on $at"""
        i = f.ins[j]
        out = s.xl0(f, j)
        if len(out) > 1 and not (i.wrs >> 1) & 1 and f.at_live.get(j, True) and any(TMP1.match(l) for l in out):
            if (i.rds >> 1) & 1 and not (i.k in ('LD', 'SD', 'ULD', 'USD', 'LWU') and i.s == 1 and i.t != 1):
                s.warn.append('%s %x: $at is both operand and scratch' % (f.name, i.a))
            if i.k in ('LD', 'SD', 'ULD', 'USD', 'LWU') and i.s == 1:
                pass
            else:
                return ['sw $1,%d($28)' % SCR2] + out + ['lw $1,%d($28)' % SCR2]
        if i.k in ('LD', 'SD', 'ULD', 'USD', 'LWU') and i.s == 1 and len(out) > 1:
            v = s.victims(i, 1)[0]
            out = [re.sub(r'^(\w+) \$1,', r'\1 $%d,' % v, l) for l in out]
            out = ['sw $%d,%d($28)' % (v, SCR1)] + out + ['lw $%d,%d($28)' % (v, SCR1)]
        return out

    def xl0(s, f, j):
        """translate a non-branch instruction"""
        i = f.ins[j]; k = i.k; w = i.w
        U = f.outU.get(j, 0)
        W = f.stW.get(j, 0)
        out = []
        rs, rt, rd = i.s, i.t, i.d
        need = lambda r: (U >> r) & 1
        def wr_uh(r, src):       # shadow write
            out.append('sw $%d,%d($28)' % (src, UH(r))); f.dirty |= 1 << r
        def with_victims(n, body, extra=()):
            v = s.victims(i, n, extra)
            for q,x in enumerate(v): out.append('sw $%d,%d($28)' % (x, SCR0 + 4*q))
            body(*v)
            for q,x in enumerate(v): out.append('lw $%d,%d($28)' % (x, SCR0 + 4*q))
        if k == 'DATA':
            r = i.rel
            return ['.word %s' % (s.L(r[1]) if r[2] < CODE_END else s.dsym(r[1], r[2]))]
        if k == 'NOP': return ['nop']
        if k == 'N':
            if i.fuse:
                sa = i.imm
                if i.fuse[0] == 'SLL': out.append('sll $%d,$%d,%d' % (rd, rt, sa))
                elif i.fuse[0] == 'SRA': out.append('sra $%d,$%d,%d' % (rd, rt, sa))
                else: out.append('srl $%d,$%d,%d' % (rd, rt, sa))
            else: out.append(s.raw_ins(i))
            for r in range(2, 32):
                if (i.wrs >> r) & 1 and need(r): s.sync(r, out); f.dirty |= 1 << r
            return out
        if k == 'FCVTW':
            return ['.word 0x%08x' % ((w & ~63) | 13)]
        if k == 'FACC':
            fs=(w>>11)&31; ft=(w>>16)&31; fd=(w>>6)&31; fn=i.x
            vs = [x for x in (31,30,29,28) if x not in (fs,ft,fd)][:2]
            a,b = vs
            if fn == 4: return ['sqrt.s $f%d,$f%d' % (fd, ft)]
            if fn == 22:
                return ['swc1 $f%d,%d($28)' % (a, FSCR0), 'sqrt.s $f%d,$f%d' % (a, ft), 'div.s $f%d,$f%d,$f%d' % (fd, fs, a)] + \
                       (['lwc1 $f%d,%d($28)' % (a, FSCR0)] if a != fd else [])
            out.append('swc1 $f%d,%d($28)' % (a, FSCR0))
            if fn in (24,25,26):
                out.append('%s $f%d,$f%d,$f%d' % ({24:'add.s',25:'sub.s',26:'mul.s'}[fn], a, fs, ft))
                out.append('swc1 $f%d,%d($28)' % (a, ACC))
            else:
                out.append('swc1 $f%d,%d($28)' % (b, FSCR1))
                out.append('mul.s $f%d,$f%d,$f%d' % (a, fs, ft))
                out.append('lwc1 $f%d,%d($28)' % (b, ACC))
                opn = 'add.s' if fn in (28,30) else 'sub.s'
                if fn in (28,29):
                    out.append('%s $f%d,$f%d,$f%d' % (opn, b, b, a)); out.append('swc1 $f%d,%d($28)' % (b, ACC+12))
                else:
                    out.append('%s $f%d,$f%d,$f%d' % (opn, b, b, a)); out.append('swc1 $f%d,%d($28)' % (b, ACC))
                out.append('lwc1 $f%d,%d($28)' % (b, FSCR1))
            out.append('lwc1 $f%d,%d($28)' % (a, FSCR0))
            if fn in (28,29): out.append('lwc1 $f%d,%d($28)' % (fd, ACC+12))
            return out
        if k == 'MULT':
            out.append('.word 0x%08x' % (w & ~0xf800)); out.append('mflo $%d' % rd)
            if need(rd): s.sync(rd, out); f.dirty |= 1 << rd
            return out
        if k == 'MULT1':
            base = {24:0x18,25:0x19,26:0x1a,27:0x1b}[i.x]
            out += ['mfhi $1','sw $1,%d($28)' % SCR2,'mflo $1','sw $1,%d($28)' % SCR3,
                    '.word 0x%08x' % ((rs<<21)|(rt<<16)|base)]
            out.extend(['mfhi $1','sw $1,%d($28)' % HI1,'mflo $1','sw $1,%d($28)' % LO1])
            out.extend(['lw $1,%d($28)' % SCR2,'mthi $1','lw $1,%d($28)' % SCR3,'mtlo $1'])
            if i.x in (24,25) and rd:
                out.append('lw $%d,%d($28)' % (rd, LO1))
                if need(rd): s.sync(rd, out); f.dirty |= 1 << rd
            return out
        if k == 'MF1':
            out.append('lw $%d,%d($28)' % (rd, HI1 if i.x == 16 else LO1))
            if need(rd): s.sync(rd, out); f.dirty |= 1 << rd
            return out
        if k == 'LWU':
            out.append('.word 0x%08x' % ((w & 0x03ffffff) | (35 << 26)))
            if need(rt): wr_uh(rt, 0)
            return out
        if k == 'LD':
            O = lambda d=0: s.offs(i, d)
            if s.is_restore(f, i):
                if (f.dirty_all >> rt) & 1:
                    out.append('lw $1,%s($%d)' % (O(4), rs)); out.append('sw $1,%d($28)' % UH(rt))
                out.append('lw $%d,%s($%d)' % (rt, O(), rs)); return out
            if need(rt) and rt:
                nw = 3 if i.x == 'Q' else 1
                for q in range(1, nw+1):
                    out.append('lw $1,%s($%d)' % (O(4*q), rs)); wr_uh(rt, 1)
                    if i.x == 'Q': out[-1] = 'sw $1,%d($28)' % UH(rt, q)
            out.append('lw $%d,%s($%d)' % (rt, O(), rs)); return out
        if k == 'SD':
            O = lambda d=0: s.offs(i, d)
            out.append('sw $%d,%s($%d)' % (rt, O(), rs))
            if s.is_save(f, i, j):
                if (f.dirty_all >> rt) & 1:
                    out.append('lw $1,%d($28)' % UH(rt)); out.append('sw $1,%s($%d)' % (O(4), rs))
                return out
            if rt == 0:
                out.append('sw $0,%s($%d)' % (O(4), rs))
                if i.x == 'Q': out.extend(['sw $0,%s($%d)' % (O(8), rs), 'sw $0,%s($%d)' % (O(12), rs)])
                return out
            s.hi_to(f, j, rt, 1, out); out.append('sw $1,%s($%d)' % (O(4), rs))
            if i.x == 'Q' and (W >> rt) & 1:
                for q in (2,3):
                    out.append('lw $1,%d($28)' % UH(rt, q)); out.append('sw $1,%s($%d)' % (O(4*q), rs))
            return out
        if k == 'ULD':
            off = i.fuse[1]
            if need(rt):
                out.extend(['lwl $1,%d($%d)' % (off+7, rs), 'lwr $1,%d($%d)' % (off+4, rs)]); wr_uh(rt, 1)
            out.extend(['lwl $%d,%d($%d)' % (rt, off+3, rs), 'lwr $%d,%d($%d)' % (rt, off, rs)])
            return out
        if k == 'USD':
            off = i.fuse[1]
            out.extend(['swl $%d,%d($%d)' % (rt, off+3, rs), 'swr $%d,%d($%d)' % (rt, off, rs)])
            s.hi_to(f, j, rt, 1, out)
            out.extend(['swl $1,%d($%d)' % (off+7, rs), 'swr $1,%d($%d)' % (off+4, rs)])
            return out
        if k == 'MOVE':
            if rd == 0: return ['nop']
            if need(rd):
                s.hi_to(f, j, rs, 1, out); wr_uh(rd, 1)
                if i.x == 'Q' and (W >> rs) & 1:
                    for q in (2,3):
                        out.append('lw $1,%d($28)' % UH(rs, q)); out.append('sw $1,%d($28)' % UH(rd, q))
            out.append('move $%d,$%d' % (rd, rs))
            return out
        if k == 'BIT':
            nm = {36:'and',37:'or',38:'xor',39:'nor'}[i.x]
            if need(rd) and rd:
                def body(a):
                    s.hi_to(f, j, rs, 1, out); s.hi_to(f, j, rt, a, out)
                    out.append('%s $1,$1,$%d' % (nm, a)); wr_uh(rd, 1)
                with_victims(1, body)
            out.append('.word 0x%08x' % w)
            return out
        if k == 'BITI':
            if need(rt) and rt:
                if i.x == 12: wr_uh(rt, 0)
                else: s.hi_to(f, j, rs, 1, out); wr_uh(rt, 1)
            out.append('.word 0x%08x' % w)
            return out
        if k in ('CMP','CMPI'):
            signed = i.x in (42, 10)
            dst = rd if k == 'CMP' else rt
            wide = (W >> rs) & 1 or (k == 'CMP' and (W >> rt) & 1)
            if not wide or dst == 0:
                out.append('.word 0x%08x' % w)
            else:
                def body(a, b):
                    s.hi_to(f, j, rs, a, out)
                    if k == 'CMP': s.hi_to(f, j, rt, b, out)
                    else: out.append('li $%d,%d' % (b, -1 if i.imm < 0 else 0))
                    if k == 'CMP': out.append('sltu $1,$%d,$%d' % (rs, rt))
                    else: out.append('sltiu $1,$%d,%d' % (rs, i.imm))
                    out.append('xor $%d,$%d,$%d' % (dst if dst not in (a,b,rs,rt) else 1, a, b) if False else 'nop')
                    out.pop()
                    out.append('beq $%d,$%d,1f' % (a, b)); out.append('nop')
                    out.append('%s $1,$%d,$%d' % ('slt' if signed else 'sltu', a, b))
                    out.append('1:')
                with_victims(2, body)
                out.append('move $%d,$1' % dst)
            if need(dst) and dst: wr_uh(dst, 0)
            return out
        if k == 'MOVC':
            widec = (W >> rt) & 1
            if not widec and not need(rd):
                return ['.word 0x%08x' % w]
            def body(a):
                if widec:
                    out.append('lw $1,%d($28)' % UH(rt)); out.append('or $%d,$1,$%d' % (a, rt))
                else: out.append('move $%d,$%d' % (a, rt))
                if need(rd):
                    if not (W >> rd) & 1: s.sync(rd, out)
                    s.hi_to(f, j, rs, 1, out)
                    out.append('%s $%d,$0,1f' % ('bne' if i.x == 10 else 'beq', a)); out.append('nop')
                    wr_uh(rd, 1); out.append('1:')
                out.append('%s $%d,$%d,$%d' % ('movz' if i.x == 10 else 'movn', rd, rs, a))
            with_victims(1, body, extra=(rd,))
            return out
        if k == 'DSHI':
            sa = i.imm; x = i.x
            if rd == 0: return ['nop']
            if x == 60:
                if need(rd): out.append('sll $1,$%d,%d' % (rt, sa)); wr_uh(rd, 1)
                out.append('move $%d,$0' % rd); return out
            if x in (62, 63):
                s.hi_to(f, j, rt, 1, out)
                out.append('%s $%d,$1,%d' % ('srl' if x == 62 else 'sra', rd, sa))
                if need(rd):
                    if x == 62: wr_uh(rd, 0)
                    else: s.sync(rd, out); f.dirty |= 1 << rd
                return out
            if sa == 0:
                if need(rd): s.hi_to(f, j, rt, 1, out); wr_uh(rd, 1)
                out.append('move $%d,$%d' % (rd, rt)); return out
            if x == 56:
                if need(rd):
                    def body(a):
                        s.hi_to(f, j, rt, 1, out)
                        out.append('sll $1,$1,%d' % sa); out.append('srl $%d,$%d,%d' % (a, rt, 32-sa))
                        out.append('or $1,$1,$%d' % a); wr_uh(rd, 1)
                    with_victims(1, body)
                out.append('sll $%d,$%d,%d' % (rd, rt, sa)); return out
            # dsrl / dsra
            def body(a):
                s.hi_to(f, j, rt, 1, out)
                out.append('sll $%d,$1,%d' % (a, 32-sa))
                if need(rd):
                    out.append('%s $1,$1,%d' % ('srl' if x == 58 else 'sra', sa)); wr_uh(rd, 1)
                out.append('srl $1,$%d,%d' % (rt, sa))
                out.append('or $1,$1,$%d' % a)
            with_victims(1, body)
            out.append('move $%d,$1' % rd)
            return out
        if k == 'DSHV':
            x = i.x
            if rd == 0: return ['nop']
            def body(a, b, c):
                s.hi_to(f, j, rt, a, out)
                out.append('andi $%d,$%d,63' % (b, rs))
                out.append('move $1,$%d' % rt)
                out.append('sltiu $%d,$%d,32' % (c, b))
                out.append('bnez $%d,2f' % c); out.append('nop')
                if x == 20: out.extend(['move $%d,$1' % a, 'move $1,$0'])
                elif x == 22: out.extend(['move $1,$%d' % a, 'move $%d,$0' % a])
                else: out.extend(['move $1,$%d' % a, 'sra $%d,$%d,31' % (a, a)])
                out.append('2:')
                out.append('andi $%d,$%d,31' % (b, b))
                out.append('beqz $%d,3f' % b); out.append('nop')
                out.append('subu $%d,$0,$%d' % (c, b))
                if x == 20:
                    out.extend(['srlv $%d,$1,$%d' % (c, c), 'sllv $%d,$%d,$%d' % (a, a, b), 'or $%d,$%d,$%d' % (a, a, c), 'sllv $1,$1,$%d' % b])
                else:
                    out.extend(['sllv $%d,$%d,$%d' % (c, a, c), 'srlv $1,$1,$%d' % b, 'or $1,$1,$%d' % c,
                            '%s $%d,$%d,$%d' % ('srlv' if x == 22 else 'srav', a, a, b)])
                out.append('3:')
                out.append('sw $%d,%d($28)' % (a, UH(rd)))
            with_victims(3, body, extra=(rd,))
            f.dirty |= 1 << rd
            out.append('move $%d,$1' % rd)
            return out
        if k in ('DADD', 'DADDI'):
            dst = rd if k == 'DADD' else rt
            if dst == 0: return ['nop']
            sub = (k == 'DADD' and i.x)
            if not need(dst):
                if k == 'DADD': out.append('%s $%d,$%d,$%d' % ('subu' if sub else 'addu', dst, rs, rt))
                else: out.append('addiu $%d,$%d,%d' % (dst, rs, i.imm))
                return out
            def body(a, b):
                s.hi_to(f, j, rs, a, out)
                if k == 'DADD':
                    s.hi_to(f, j, rt, b, out)
                    out.append('%s $%d,$%d,$%d' % ('subu' if sub else 'addu', a, a, b))
                    if sub:
                        out.append('sltu $%d,$%d,$%d' % (b, rs, rt)); out.append('subu $%d,$%d,$%d' % (a, a, b))
                        out.append('subu $1,$%d,$%d' % (rs, rt))
                    else:
                        out.append('addu $1,$%d,$%d' % (rs, rt)); out.append('sltu $%d,$1,$%d' % (b, rt))
                        out.append('addu $%d,$%d,$%d' % (a, a, b))
                else:
                    out.append('addiu $1,$%d,%d' % (rs, i.imm))
                    if i.imm < 0:
                        out.append('sltiu $%d,$%d,%d' % (b, rs, -i.imm)); out.append('subu $%d,$%d,$%d' % (a, a, b))
                    else:
                        out.append('sltu $%d,$1,$%d' % (b, rs)); out.append('addu $%d,$%d,$%d' % (a, a, b))
                wr_uh(dst, a)
            with_victims(2, body)
            out.append('move $%d,$1' % dst)
            return out
        raise Exception('xl: %s at %x' % (k, i.a))

    def emit_unit_branch(s, f, j, out):
        ins = f.ins; i = ins[j]; d = ins[j+1]; k = i.k
        W = f.stW.get(j, 0)
        if f.stW.get(j) is None:
            dx = ['nop']
        else:
            dx = s.xl(f, j+1)
        pre = []; post = []
        if k == 'BR':
            wide = (W & ((1<<i.s)|(1<<i.t))) & ~1
            x = i.x
            if wide:
                v = [r for r in (24,25,15) if r not in (i.s, i.t)][:1]; a = v[0]
                pre.append('sw $%d,%d($28)' % (a, SCR0))
                if x in ('beq','bne'):
                    s.hi_to(f, j, i.s, 1, pre); s.hi_to(f, j, i.t, a, pre)
                    pre += ['xor $1,$1,$%d' % a, 'xor $%d,$%d,$%d' % (a, i.s, i.t), 'or $1,$1,$%d' % a]
                    cond = 'beq' if x == 'beq' else 'bne'
                elif x in ('bltz','bgez'):
                    s.hi_to(f, j, i.s, 1, pre); cond = None
                else:
                    s.hi_to(f, j, i.s, 1, pre)
                    pre += ['or $%d,$1,$%d' % (a, i.s), 'sltiu $%d,$%d,1' % (a, a), 'slt $1,$1,$0', 'or $1,$1,$%d' % a]
                    cond = 'bne' if x == 'blez' else 'beq'
                pre.append('lw $%d,%d($28)' % (a, SCR0))
                if f.at_live.get(j, True) and not (i.rds >> 1) & 1: s.warn.append('%s %x: wide branch clobbers live $at' % (f.name, i.a))
                if cond is None: bt = (x, '$1,')
                else: bt = (cond, '$1,$0,')
                brd = 1 << 1
            else:
                if x in ('beq','bne'): bt = (x, '$%d,$%d,' % (i.s, i.t))
                else: bt = (x, '$%d,' % i.s)
                brd = i.rds | (2 if (i.s == 1 or i.t == 1) else 0)
            def btxt(inv, target, lik=False):
                nm = INV[bt[0]] if inv else bt[0]
                return '%s%s %s%s' % (nm, 'l' if lik else '', bt[1], target)
        elif k == 'BC1':
            bt = (i.x, ''); brd = 0
            def btxt(inv, target, lik=False):
                return '%s%s %s' % (INV[bt[0]] if inv else bt[0], 'l' if lik else '', target)
        simple_d = len(dx) == 1
        dw = d.wrs | (0 if simple_d else 2)
        T = s.L(i.tgt) if i.tgt is not None else None
        if k in ('BR','BC1'):
            if simple_d:
                out += pre; out.append(btxt(False, T, i.lik)); out += dx
            elif i.lik:
                out += pre; out.append(btxt(True, '9f')); out.append('nop'); out += dx
                out.append('b %s' % T); out.append('nop'); out.append('9:')
            elif not (dw & brd) and not pre:
                out += dx; out.append(btxt(False, T)); out.append('nop')
            else:
                out += pre; out.append(btxt(True, '9f')); out.append('nop'); out += dx
                out.append('b %s' % T); out.append('nop'); out.append('9:'); out += dx
            return
        g = s.call_info(i) if k in ('J','JAL') else None
        is_tail = (k == 'J' and not (f.a <= i.tgt < f.end))
        syncs = []
        if g is not None and (k == 'JAL' or is_tail) and f.stW.get(j) is not None:
            Wd = f.stW_after_delay(j)
            for r in range(4, 12):
                if (g.nI >> r) & 1 and not (Wd >> r) & 1: s.sync(r, syncs)
        if k in ('JAL','JALR') and f.stW.get(j) is not None:
            after = f.outU.get(j, 0) & RETS
            gr = g.rW if g is not None else 0
            for r in (2, 3):
                if (after >> r) & 1 and not (gr >> r) & 1: s.sync(r, post); f.dirty |= 1 << r
        if k == 'J': jt = 'j %s' % T
        elif k == 'JAL': jt = 'jal %s' % T
        elif k == 'JR': jt = 'jr $%d' % i.s
        else: jt = '.word 0x%08x' % i.w
        if simple_d and not syncs:
            out.append(jt); out += dx
        else:
            if k in ('JR','JALR') and ((dw >> i.s) & 1 or i.s == 1):
                out.append('sw $%d,%d($28)' % (i.s, SCR3)); out += dx; out += syncs
                out.append('lw $1,%d($28)' % SCR3)
                out.append('jr $1' if k == 'JR' else 'jalr $%d,$1' % i.d)
            else:
                out += dx; out += syncs; out.append(jt)
            out.append('nop')
        out += post

    def game_order(s, path):
        if not path or not os.path.exists(path): return []
        import bisect
        byname = dict((f.cname, k) for k, f in enumerate(s.funcs) if f.cname)
        def ends_uncond(f):          # function ends with an unconditional jump
            ins = getattr(f, 'ins', None)
            if f.bad or f.hle: return True
            if not ins: return False
            n = len(ins)
            while n > 2 and ins[n - 1].w == 0 and ins[n - 2].k not in ('J', 'JR', 'BR', 'BC1', 'JAL', 'JALR'): n -= 1
            if n < 2: return False
            b = ins[n - 2]
            return b.k in ('J', 'JR') or (b.k == 'BR' and b.x == 'beq' and b.s == b.t)
        fixed = set(); pe = s.e.base
        for k, f in enumerate(s.funcs):
            if any(x in s.labels and s.e.w(x) for x in range(pe, f.a, 4)): fixed.add(k)
            pe = f.end
            if not ends_uncond(f): fixed.add(k); fixed.add(k + 1)
            if f.bad or f.hle: continue
            for i in f.ins:
                if i.k in ('BR', 'BC1') and i.tgt is not None and not (f.a <= i.tgt < f.end):
                    fixed.add(k); q = bisect.bisect_right(s.fstarts, i.tgt) - 1
                    if q >= 0: fixed.add(q)
        out = []; seen = set(); skipped = 0
        for l in open(path):
            n = l.split()[0] if l.strip() and not l.startswith('#') else None
            if not n: continue
            if n.startswith('ps2_'): k = byname.get(n[4:])
            elif re.fullmatch(r'L[0-9a-f]{8}', n): k = bisect.bisect_right(s.fstarts, int(n[1:], 16)) - 1; k = k if k >= 0 and int(n[1:], 16) < s.funcs[k].end else None
            else: k = None
            if k is None or k in seen: continue
            seen.add(k)
            if k in fixed: skipped += 1; continue
            out.append(s.funcs[k])
        s.order_note = 'function order: %d moved to the front, %d named in the order file stay in place (fall-through or a branch across the border)' % (len(out), skipped)
        return out

    def emit(s, path_asm, path_data):
        e = s.e
        o = []
        o.append('# generated by tools/recomp.py - do not edit')
        o.append('.set noreorder\n.set noat\n.section .ps2text,"ax",@progbits\n.align 4')
        stubs = []
        stats = collections.Counter()
        fi = 0; a = e.base
        nf = len(s.funcs)
        def gap(a0, a1):
            for x in range(a0, a1, 4):
                if x in s.labels: o.append('%s:' % s.L(x))
                r = s.rel.get(x)
                if r and r[0] == 2:
                    o.append('.word %s' % (s.L(r[1]) if r[2] < CODE_END else s.dsym(r[1], r[2])))
                elif x in s.labels: o.append('.word 0x%08x' % e.w(x))
        def _gameorder_default():
            root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
            p = os.path.join(root, 'upstream', 'tools', 'pgo', 'gameorder.txt')
            return p if os.path.exists(p) else ''
        hot = s.game_order(os.environ.get('GAMEORDER', _gameorder_default()))
        hotset = set(id(f) for f in hot); cold_o = o; nhot = len(hot)
        o = hot_o = []
        for fi_, f in enumerate(hot + s.funcs):
            if fi_ == nhot: o = cold_o
            if fi_ >= nhot:
                if f.a > a: gap(a, f.a)
                a = f.end
                if id(f) in hotset: continue
            if f.cname: o.append('.globl ps2_%s\nps2_%s:' % (f.cname, f.cname))
            if f.bad or f.hle:
                nm = f.cname or ('anon_%x' % f.a)
                stats['hle' if f.hle else 'bad'] += 1
                o.append('%s:' % s.L(f.a))
                if nm in s.keep:
                    ret = s.keep[nm] == '%'
                    gr = [1] + ([] if ret else [2, 3]) + list(range(4, 16)) + [24, 25, 31]; fr = list(range(1 if ret else 0, 20))
                    sz = (len(gr) + len(fr)) * 4 + 8; sz = (sz + 15) & ~15
                    if nm in FASTASM: o.append('j fast_%s\nnop' % nm)
                    o.append('.globl thunk_%s\nthunk_%s:' % (nm, nm))
                    o.append('addiu $29,$29,-%d' % sz)
                    for k, r in enumerate(gr): o.append('sw $%d,%d($29)' % (r, k * 4))
                    for k, r in enumerate(fr): o.append('swc1 $f%d,%d($29)' % (r, (len(gr) + k) * 4))
                    o.append('jal hle_%s\nnop' % nm)
                    for k, r in enumerate(gr): o.append('lw $%d,%d($29)' % (r, k * 4))
                    for k, r in enumerate(fr): o.append('lwc1 $f%d,%d($29)' % (r, (len(gr) + k) * 4))
                    o.append('jr $31\naddiu $29,$29,%d' % sz)
                else: o.append('j hle_%s\nnop' % nm)
                stubs.append((nm, f))
                for x in range(f.a+4, f.end, 4):
                    if x in s.labels: o.append('%s = %s' % (s.L(x), s.L(f.a)))
                continue
            body = s.begin(f)
            for rnd in (0, 1):
                if rnd:
                    body = []
                    f.dirty = 0
                ins = f.ins; n = len(ins); j = 0
                while j < n:
                    i = ins[j]
                    if i.a in s.labels: body.append('%s:' % s.L(i.a))
                    if j == 0 and TRACE: body.append('sw $31,%d($28)' % DBG_RA)
                    if j == 0 and f.cname in s.mask0:
                        body.append('sll $4,$4,4\nsrl $4,$4,4')
                    if j == 0 and f.cname in s.cond:
                        body.append('lui $1,%%hi(%s)\nlw $1,%%lo(%s)($1)\nbeqz $1,8f\nnop\nj native_%s\nnop\n8:' % (s.cond[f.cname], s.cond[f.cname], f.cname))
                    if j == 0 and f.cname in s.skips:
                        body.append('lui $1,%hi(gs_skip_fl)\nlw $1,%lo(gs_skip_fl)($1)\nbeqz $1,9f\nnop\njr $31\nli $2,1\n9:')
                    if j == 0 and f.cname in s.skipf:
                        body.append('lui $1,%%hi(%s)\nlw $1,%%lo(%s)($1)\nbeqz $1,7f\nnop\njr $31\nli $2,%s\n7:' % (s.skipf[f.cname][0], s.skipf[f.cname][0], s.skipf[f.cname][1]))
                    if j == 0 and f.cname in s.hooks:
                        body.append('addiu $29,$29,-48\nsw $31,0($29)')
                        for q in range(4, 12): body.append('sw $%d,%d($29)' % (q, 4*q - 8))
                        body.append('jal hook_%s\nnop' % f.cname)
                        for q in range(4, 12): body.append('lw $%d,%d($29)' % (q, 4*q - 8))
                        body.append('lw $31,0($29)\naddiu $29,$29,48')
                    if i.k in ('BR','BC1','J','JAL','JR','JALR'):
                        body += s.branch(f, j); j += 2
                    else:
                        if f.stW.get(j) is None and i.k != 'DATA':
                            body.append('nop' if i.k not in ('N',) or i.fuse else s.raw_ins(i))
                        else: body += s.insn(f, j)
                        j += 1
                d = f.dirty & CALLEE & ~(1<<31)
                if d == f.dirty_all: break
                f.dirty_all = d; f.dirty = 0
            body = s.end(f, body)
            stats['emitted'] += 1; stats['lines'] += len(body); stats['ins'] += len(f.ins)
            o += body
        gap(a, CODE_END)
        o.append('L%08x:' % CODE_END)
        o[2:2] = ['.align 6'] + hot_o + ['.globl ps2_hot_end\nps2_hot_end:', '.word 0', '.align 6']
        open(os.path.join(os.path.dirname(path_asm), 'gameorder_emitted.txt'), 'w').write(''.join('%s\n' % s.L(f.a) for f in hot))
        stats['moved'] = nhot
        o.append('.section .ps2stub,"ax",@progbits')
        for nm, f in stubs:
            o.append('.weak hle_%s\nhle_%s:' % (nm, nm))
            o.append('lui $1,%hi(1f)\nj rt_unimpl\naddiu $1,$1,%lo(1f)')
            o.append('.section .rodata.str1.4,"aMS",@progbits,1\n1: .asciz "%s%s"\n.section .ps2stub' % (nm, (' [' + f.bad + ']') if f.bad else ''))
        for off,(ty,tg,sv) in sorted(s.rel.items()):
            if ty == 2 and off >= CODE_END and sv < CODE_END: o.append('.globl L%08x' % tg)
        open(path_asm, 'w').write('\n'.join(o) + '\n')
        img = bytearray(e.image)
        dfix = []
        for off,(t,tg,sv) in s.rel.items():
            if t == 2 and off >= CODE_END:
                dfix.append((off, s.L(tg) if sv < CODE_END else s.dsym(tg, sv)))
        dfix.sort()
        binp = os.path.splitext(path_data)[0] + '.bin'
        open(binp, 'wb').write(img)
        d = ['# generated by tools/recomp.py', '.section .ps2dataB,"aw",@progbits\n.globl ps2B\nps2B:', '.section .ps2dataA,"aw",@progbits\n.globl ps2A\nps2A:']
        def blob(a0, a1):
            pos = a0
            for off, tg in dfix:
                if off < a0 or off >= a1: continue
                if off > pos: d.append('.incbin "%s",%d,%d' % (binp, pos - e.base, off - pos))
                d.append('.word %s' % tg); pos = off + 4
            if a1 > pos: d.append('.incbin "%s",%d,%d' % (binp, pos - e.base, a1 - pos))
        blob(CODE_END, SPLIT)
        d.append('.section .ps2dataB,"aw",@progbits')
        fend = e.base + e.filesz
        blob(SPLIT, fend)
        d.append('.section .ps2bss,"aw",@nobits\n.space %d' % (e.end - fend))
        d.append('.section .ps2hole,"aw",@progbits\n.space 0x10000')
        d.append('.globl ps2_gp, ps2_shadow, ps2_end\nps2_gp = ps2B%+d\nps2_shadow = ps2B%+d\nps2_end = ps2B%+d' % (GP_NEW - D_B - SPLIT, SHADOW - D_B - SPLIT, e.end - SPLIT))
        seen = set()
        for a_, sz, t, b, sh, n in e.syms:
            if t in (0, 1) and b == 1 and a_ >= CODE_END and a_ < e.end and re.fullmatch(r'[A-Za-z_]\w*', n) and n not in seen:
                seen.add(n); d.append('.globl ps2_%s\nps2_%s = %s' % (n, n, s.dsym(a_, a_)))
        open(path_data, 'w').write('\n'.join(d) + '\n')
        return stats, stubs

    # --- interfaz frontend -> backend -------------------------------------
    def begin(s, f):
        """Prepara una pasada de emision de la funcion f."""
        if not hasattr(f, 'at_live'):
            s.at_liveness(f)
        f.dirty = 0
        f.dirty_all = 0
        return []

    def insn(s, f, j):
        """Lineas de una instruccion no-rama."""
        return s.xl(f, j)

    def branch(s, f, j):
        """Lineas de una unidad de rama (rama + delay slot)."""
        out = []
        s.emit_unit_branch(f, j, out)
        return out

    def end(s, f, body):
        """Cierra la pasada; el estado de $gp queda en f.dirty."""
        return body

TRACE = bool(os.environ.get('RECOMP_TRACE'))
DBG_RA = -0x8000 + 0x230
TMP1 = re.compile(r'^\w+(\.\w)? \$1,')
