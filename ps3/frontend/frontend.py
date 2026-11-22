#!/usr/bin/env python3
"""Frontend del recompilador: decode, funciones, CFG y analisis.

Extraido de upstream r16 (`tools/recomp.py`, lineas 1-533) sin cambios
funcionales. La emision vive en un backend aparte (ver `backend_allegrex.py`).
Regla del port: upstream/ no se edita; este archivo es la copia fijada.
"""
import sys, struct, re, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout import *

class I:
    __slots__ = ('a','w','k','d','s','t','imm','x','tgt','rel','lik','fuse','rds','wrs')

BAD='BAD'
def decode(a, w):
    i = I(); i.a=a; i.w=w; i.rel=None; i.tgt=None; i.lik=False; i.fuse=None; i.x=None
    op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31; rd=(w>>11)&31; sa=(w>>6)&31; fn=w&63
    i.s=rs; i.t=rt; i.d=rd; i.imm=sx(w&0xffff)
    rds=0; wrs=0; k='N'
    def R(*r):
        m=0
        for x in r: m|=1<<x
        return m
    if w==0: k='N'
    elif op==0:
        if fn in (0,2,3): k='N'; rds=R(rt); wrs=R(rd)
        elif fn in (4,6,7): k='N'; rds=R(rs,rt); wrs=R(rd)
        elif fn==8: k='JR'; rds=R(rs)
        elif fn==9: k='JALR'; rds=R(rs); wrs=R(rd)
        elif fn in (10,11): k='MOVC'; i.x=fn; rds=R(rs,rt,rd); wrs=R(rd)
        elif fn==12: k=BAD
        elif fn==13: k='N'
        elif fn==15: k='NOP'
        elif fn in (16,18): k='N'; wrs=R(rd)
        elif fn in (17,19): k='N'; rds=R(rs)
        elif fn in (20,22,23): k='DSHV'; i.x=fn; rds=R(rs,rt); wrs=R(rd)
        elif fn in (24,25): k='MULT' if rd else 'N'; rds=R(rs,rt); wrs=R(rd)
        elif fn in (26,27): k='N'; rds=R(rs,rt)
        elif fn in (32,33,34,35):
            if fn==33 and rt==0: k='N'
            k='N'; rds=R(rs,rt); wrs=R(rd)
        elif fn in (36,37,38,39):
            rds=R(rs,rt); wrs=R(rd)
            if fn==37 and (rt==0 or rs==0): k='MOVE'; i.s = rs if rt==0 else rt
            else: k='BIT'; i.x=fn
        elif fn in (42,43): k='CMP'; i.x=fn; rds=R(rs,rt); wrs=R(rd)
        elif fn in (44,45,46,47):
            rds=R(rs,rt); wrs=R(rd)
            if fn in (44,45) and rt==0: k='MOVE'
            elif fn in (44,45) and rs==0: k='MOVE'; i.s=rt
            else: k='DADD'; i.x = fn>=46
        elif 48<=fn<=54: k='NOP'
        elif fn in (56,58,59,60,62,63): k='DSHI'; i.x=fn; i.imm=sa; rds=R(rt); wrs=R(rd)
        else: k=BAD
    elif op==1:
        if rt in (0,1,2,3): k='BR'; i.x=('bltz','bgez')[rt&1]; i.lik=rt>=2; i.t=0; rds=R(rs)
        else: k=BAD
    elif op==2: k='J'
    elif op==3: k='JAL'; wrs=R(31)
    elif op in (4,5,20,21): k='BR'; i.x=('beq','bne')[op&1]; i.lik=op>=20; rds=R(rs,rt)
    elif op in (6,7,22,23): k='BR'; i.x=('blez','bgtz')[op&1]; i.lik=op>=22; i.t=0; rds=R(rs)
    elif op in (8,9): k='N'; rds=R(rs); wrs=R(rt)
    elif op in (10,11): k='CMPI'; i.x=op; rds=R(rs); wrs=R(rt)
    elif op in (12,13,14): k='BITI'; i.x=op; i.imm=w&0xffff; rds=R(rs); wrs=R(rt)
    elif op==15: k='N'; wrs=R(rt)
    elif op==16:
        if w in (0x42000038, 0x42000039): k='NOP'
        else: k=BAD
    elif op==17:
        fmt=rs
        if fmt==0: k='N'; wrs=R(rt)
        elif fmt==2: k='N'; wrs=R(rt)
        elif fmt in (4,6): k='N'; rds=R(rt)
        elif fmt==8: k='BC1'; i.x=('bc1f','bc1t')[rt&1]; i.lik=bool(rt&2)
        elif fmt==16:
            if fn in (0,1,2,3,5,6,7,13,48,50,52,54) or fn in (49,51,53,55,56,58,60,62): k='N'
            elif fn==36: k='FCVTW'
            elif fn in (4,22,24,25,26,28,29,30,31): k='FACC'; i.x=fn
            else: k=BAD
        elif fmt==20 and fn==32: k='N'
        else: k=BAD
    elif op==18: k=BAD
    elif op in (24,25): k='DADDI'; rds=R(rs); wrs=R(rt)
    elif op in (26,27,44,45): k='UNAL'; i.x=op; rds=R(rs,rt); wrs=R(rt) if op<28 else 0
    elif op==28:
        if fn==40 and sa==24 and rt==0: k='MOVE'; i.x='Q'; rds=R(rs); wrs=R(rd)
        elif fn in (24,25) : k='MULT1'; i.x=fn; rds=R(rs,rt); wrs=R(rd)
        elif fn in (26,27): k='MULT1'; i.x=fn; rds=R(rs,rt)
        elif fn in (16,18): k='MF1'; i.x=fn; wrs=R(rd)
        else: k=BAD
    elif op==30: k='LD'; i.x='Q'; rds=R(rs); wrs=R(rt)
    elif op==31: k='SD'; i.x='Q'; rds=R(rs,rt)
    elif op in (32,33,34,35,36,37,38): k='N'; rds=R(rs) | (R(rt) if op in (34,38) else 0); wrs=R(rt)
    elif op==39: k='LWU'; rds=R(rs); wrs=R(rt)
    elif op in (40,41,42,43,46): k='N'; rds=R(rs,rt)
    elif op==47: k='NOP'
    elif op==49: k='N'; rds=R(rs)
    elif op==57: k='N'; rds=R(rs)
    elif op==55: k='LD'; i.x='D'; rds=R(rs); wrs=R(rt)
    elif op==63: k='SD'; i.x='D'; rds=R(rs,rt)
    else: k=BAD
    i.k=k; i.rds=rds & ~1; i.wrs=wrs & ~1
    return i

class Func:
    pass

class Recomp:
    def __init__(s, elf, hle):
        s.e = elf; s.hooks = set(h[1:] for h in hle if h.startswith('@')); s.skips = set(h[1:] for h in hle if h.startswith('?')); s.cond = dict(h[1:].split(':') for h in hle if h.startswith('=')); s.mask0 = set(h[1:] for h in hle if h.startswith('&')); s.keep = dict((h[1:], h[0]) for h in hle if h[0] in '!%'); s.skipf = dict((h[1:].split(':')[0], (h[1:].split(':') + ['1'])[1:3]) for h in hle if h.startswith('^')); s.hle = set(h.lstrip('!%') for h in hle if h[0] not in '~@&?=^'); s.hle_re = [re.compile(h[1:]) for h in hle if h.startswith('~')]
        s.labels = set(); s.hwlog = []; s.warn = []
        s.prep_relocs()
        s.prep_funcs()

    # relocations
    def region_shift(s, addr):
        return D_A if addr < SPLIT else D_B

    def prep_relocs(s):
        e = s.e
        s.rel = {}
        lasthi = {}
        pend = collections.defaultdict(list)
        for o,t,si in e.rels:
            w = e.w(o); sv = e.syms[si][0]
            if t == 5:
                lasthi[si] = w & 0xffff; pend[si].append(o); s.rel[o] = [5, None, sv]
            elif t == 6:
                tg = ((lasthi.get(si, 0) << 16) + sx(w & 0xffff)) & 0xffffffff
                s.rel[o] = [6, tg, sv]
                for h in pend[si]: s.rel[h][1] = tg
                pend[si] = []
            elif t == 4: s.rel[o] = [4, (w & 0x3ffffff) << 2, sv]
            elif t == 2:
                if w >= e.base: s.rel[o] = [2, w, sv if sv >= e.base else w]
            elif t in (7, 8): s.rel[o] = [7, GP_OLD + sx(w & 0xffff), sv if t == 7 else GP_OLD]
        for o,(t,tg,sv) in s.rel.items():
            if t in (2,5,6) and sv < CODE_END and tg is not None: s.labels.add(tg)

    # functions
    def prep_funcs(s):
        e = s.e
        fsyms = sorted((a,sz,n) for a,sz,t,b,sh,n in e.syms if t==2 and a < CODE_END)
        names = collections.Counter(n for a,sz,n in fsyms)
        s.funcs = []; s.fbyaddr = {}
        s.dataw = set(o for o,(t,tg,sv) in s.rel.items() if t==2 and o < CODE_END)
        prev_end = e.base
        for a,sz,n in fsyms:
            if a < prev_end: continue
            f = Func(); f.a=a; f.end=a+sz; f.name=n
            f.cname = n if (names[n]==1 and re.fullmatch(r'[A-Za-z_]\w*', n)) else None
            s.funcs.append(f); s.fbyaddr[a]=f; prev_end=f.end
            s.labels.add(a)
        s.fstarts = [f.a for f in s.funcs]
        for f in s.funcs: s.decode_func(f)

    def decode_func(s, f):
        e = s.e
        ins = []
        f.bad = None
        a = f.a
        while a < f.end:
            if a in s.dataw:
                i = I(); i.a=a; i.w=e.w(a); i.k='DATA'; i.rel=s.rel.get(a); i.rds=i.wrs=0; i.fuse=None; i.lik=False
            else:
                i = decode(a, e.w(a)); i.rel = s.rel.get(a)
                if i.k == BAD and f.bad is None: f.bad = '%x:%08x' % (a, i.w)
                if i.k in ('BR','BC1'): i.tgt = a + 4 + (i.imm << 2); s.labels.add(i.tgt)
                elif i.k in ('J','JAL'):
                    i.tgt = (a & 0xf0000000) | ((i.w & 0x3ffffff) << 2); s.labels.add(i.tgt)
            ins.append(i); a += 4
        f.ins = ins
        f.hle = bool(f.cname) and (f.cname in s.hle or any(p.search(f.cname) for p in s.hle_re))

    def finish_decode(s):
        """peephole fusions and validity checks"""
        nbad = 0
        for f in s.funcs:
            ins = f.ins
            n = len(ins)
            if not f.bad and not f.hle: s.remap_hw(f)
            for j,i in enumerate(ins):
                nx = ins[j+1] if j+1 < n else None
                isbr = i.k in ('BR','BC1','J','JAL','JR','JALR')
                if isbr:
                    if nx is None or nx.k in ('BR','BC1','J','JAL','JR','JALR','DATA') or nx.a in s.labels:
                        if f.bad is None: f.bad = 'delay@%x' % i.a
                    continue
                prev_br = j>0 and ins[j-1].k in ('BR','BC1','J','JAL','JR','JALR')
                if nx is None or nx.a in s.labels or prev_br:
                    if i.k=='UNAL' and i.fuse is None and f.bad is None: f.bad='unal@%x'%i.a
                    continue
                if i.k=='DSHI' and i.x==60 and nx.k=='DSHI' and nx.x in (62,63) and nx.t==i.d and nx.d==i.d \
                        and not (nx.x==62 and nx.imm==0) and i.fuse is None:
                    i.fuse=('SLL',); nx.fuse=('SRA' if nx.x==63 else 'SRL',)
                    i.k='N'; nx.k='N'
                if i.k=='UNAL' and i.fuse is None:
                    ok = nx.k=='UNAL' and nx.t==i.t and nx.s==i.s and {i.x,nx.x} in ({26,27},{44,45}) and i.t!=i.s
                    if ok:
                        lo = i if i.x in (27,45) else nx; hi_ = nx if lo is i else i
                        ok = hi_.imm == lo.imm + 7
                    if ok:
                        i.fuse=('UL', lo.imm); nx.fuse=('SKIP',); nx.k='NOP'
                        i.k = 'ULD' if i.x in (26,27) else 'USD'
                        if i.k=='USD': i.wrs=0
                    elif f.bad is None: f.bad = 'unal@%x' % i.a
            if f.bad: nbad += 1
        return nbad

    def remap_hw(s, f):
        """hardware page base registers -> fake pages / scratchpad"""
        ins = f.ins
        for j,i in enumerate(ins):
            if i.k != 'N' or (i.w >> 26) != 15 or i.rel: continue
            v = i.w & 0xffff
            if v == 0x2000 and f.name in UNCACHED:
                i.w &= 0xffff0000; i.imm = 0
                s.hwlog.append('%s %x uncached' % (f.name, i.a)); continue
            if v not in HWMAP: continue
            if v in HWFORCE.get(f.name, ()):
                i.w = (i.w & 0xffff0000) | HWMAP[v]; i.imm = HWMAP[v]
                s.hwlog.append('%s %x %04x forced' % (f.name, i.a, v)); continue
            reg = i.t; mem = False
            for q in ins[j+1:j+40]:
                if q.k == 'DATA': break
                op = q.w >> 26
                if op >= 30 and q.k in ('N','LD','SD','LWU') and q.s == reg: mem = True
                if op == 13 and q.s == reg and v in (0x1000, 0x1200) and q.k == 'BITI': mem = True
                if (q.wrs >> reg) & 1 and not (op == 13 and q.s == reg): break
                if q.k in ('JR','J'): break
            if mem:
                i.w = (i.w & 0xffff0000) | HWMAP[v]
                i.imm = HWMAP[v]          # backend_c emite desde imm, no desde w
                s.hwlog.append('%s %x %04x' % (f.name, i.a, v))

    def build_cfg(s, f):
        """control flow graph of a function"""
        ins = f.ins; n = len(ins)
        idx2u = {}; units = []
        j = 0
        while j < n:
            idx2u[j] = len(units)
            if ins[j].k in ('BR','BC1','J','JAL','JR','JALR'):
                units.append((j, True)); j += 2
            else:
                units.append((j, False)); j += 1
        f.units = units
        a2u = lambda a: idx2u.get((a - f.a) >> 2) if f.a <= a < f.end else None
        jt = [a2u(i.rel[1]) for i in ins if i.k=='DATA' and i.rel and f.a <= i.rel[1] < f.end]
        jt += [a2u(t) for t in s.jt_targets.get(f.a, ())]
        jt = [u for u in set(jt) if u is not None]
        succ = []
        for ui,(j,hd) in enumerate(units):
            i = ins[j]; nxt = ui+1 if ui+1 < len(units) else None
            k = i.k
            if k in ('BR','BC1'):
                succ.append([(a2u(i.tgt), 'T'), (nxt, 'F')])
            elif k == 'J':
                u = a2u(i.tgt)
                succ.append([(u, 'T')] if u is not None else [(None, 'TAIL')])
            elif k == 'JAL' or k == 'JALR': succ.append([(nxt, 'C')])
            elif k == 'JR':
                if i.s == RA or not jt: succ.append([(None, 'RET' if i.s == RA else 'ITAIL')])
                else: succ.append([(u, 'T') for u in jt])
            elif k == 'DATA': succ.append([])
            else: succ.append([(nxt, 'F')])
        f.succ = succ
        pred = [[] for _ in units]
        for ui, sl in enumerate(succ):
            for u,kind in sl:
                if u is not None: pred[u].append(ui)
        f.pred = pred

    def fwd_ins(s, i, W, E):
        """forward wide / entry-value masks after instruction i"""
        k = i.k
        if k == 'N' or k in ('CMP','CMPI','MULT','MULT1','MF1','FCVTW','FACC','NOP'):
            W &= ~i.wrs
        elif k in ('LD','LWU','DADD','DADDI','DSHV','ULD'):
            if k=='LD' and i.x=='Q' and (i.t, i.imm) in s.cur_saves and i.s==SP: W &= ~i.wrs
            elif k=='LD' and i.x=='D' and (i.t, i.imm) in s.cur_saves and i.s==SP: W &= ~i.wrs
            else: W |= i.wrs
        elif k == 'DSHI':
            if i.x == 63 or (i.x == 62 and i.imm > 0): W &= ~i.wrs
            else: W |= i.wrs
        elif k == 'MOVE':
            W = (W | i.wrs) if (W >> i.s) & 1 else (W & ~i.wrs)
        elif k == 'BIT':
            W = (W | i.wrs) if ((W >> i.s) | (W >> i.t)) & 1 else (W & ~i.wrs)
        elif k == 'BITI':
            W = (W | i.wrs) if (i.x != 12 and (W >> i.s) & 1) else (W & ~i.wrs)
        elif k == 'MOVC':
            W = (W | i.wrs) if ((W >> i.s) | (W >> i.d)) & 1 else W
        W &= ~1
        E &= ~i.wrs
        return W, E

    def call_info(s, i):
        """callee of J/JAL to a function start"""
        return s.fbyaddr.get(i.tgt)

    def forward(s, f):
        ins = f.ins; units = f.units
        n = len(units)
        inW = [None]*n; inE = [None]*n
        inW[0] = f.pW & ARGS; inE[0] = CALLEE
        saves = set(); s.cur_saves = f.saves
        work = [0]; changed_callees = set()
        f.stW = {}
        f.stE = {}
        retW = 0
        while work:
            u = work.pop()
            W, E = inW[u], inE[u]
            j, hd = units[u]
            i = ins[j]
            f.stW[j] = W; f.stE[j] = E
            if i.k == 'SD' and i.s == SP and (E >> i.t) & 1 and not (W >> i.t) & 1:
                saves.add((i.t, i.imm))
            if not hd:
                W2, E2 = s.fwd_ins(i, W, E)
                outs = [(su, W2, E2) for su,kind in f.succ[u]]
            else:
                d = ins[j+1]
                f.stW[j+1] = W; f.stE[j+1] = E
                if d.k == 'SD' and d.s == SP and (E >> d.t) & 1 and not (W >> d.t) & 1:
                    saves.add((d.t, d.imm))
                Wb, Eb = W, E
                if i.k == 'JALR': Wb &= ~i.wrs; Eb &= ~i.wrs
                if i.k == 'JAL': Eb &= ~(1<<31)
                Wd, Ed = s.fwd_ins(d, Wb, Eb)
                outs = []
                for su,kind in f.succ[u]:
                    if kind == 'F' and i.lik: outs.append((su, Wb, Eb)); continue
                    if kind == 'C':
                        g = s.call_info(i) if i.k == 'JAL' else None
                        Wc = Wd & ~CALLER; Ec = Ed & ~CALLER
                        if g is not None:
                            a = Wd & ARGS
                            if a & ~g.pW: g.pW |= a; changed_callees.add(g)
                            Wc |= g.rW; g.ret_users.add(f)
                        outs.append((su, Wc, Ec))
                    elif kind == 'TAIL':
                        g = s.call_info(i)
                        if g is not None:
                            a = Wd & ARGS
                            if a & ~g.pW: g.pW |= a; changed_callees.add(g)
                            retW |= g.rW; g.ret_users.add(f)
                    elif kind == 'RET': retW |= Wd & RETS
                    else: outs.append((su, Wd, Ed))
            for su, W2, E2 in outs:
                if su is None: continue
                if inW[su] is None: inW[su] = W2; inE[su] = E2; work.append(su)
                else:
                    nw = inW[su] | W2; ne = inE[su] & E2
                    if nw != inW[su] or ne != inE[su]: inW[su] = nw; inE[su] = ne; work.append(su)
        f.saves_new = saves
        f.inW = inW
        return retW, changed_callees

    # backward need-upper analysis
    def is_save(s, f, i, j):
        return i.k=='SD' and i.s==SP and (i.t, i.imm) in f.saves and (f.stE.get(j,0)>>i.t)&1 and not (f.stW.get(j,0)>>i.t)&1
    def is_restore(s, f, i):
        return i.k=='LD' and i.s==SP and (i.t, i.imm) in f.saves and (CALLEE>>i.t)&1

    def bwd_ins(s, f, j, U):
        """need-upper mask before an instruction"""
        i = f.ins[j]; k = i.k
        W = f.stW.get(j)
        if W is None: return U
        mw = lambda r: ((W >> r) & 1) << r
        if k in ('N','CMPI','MULT','MULT1','MF1','FCVTW','FACC','NOP','LWU','ULD','DATA'):
            if k == 'CMPI': return (U & ~i.wrs) | mw(i.s)
            return U & ~i.wrs
        if k == 'LD': return U & ~i.wrs
        if k == 'SD':
            if s.is_save(f, i, j): return U
            return U | mw(i.t)
        if k == 'USD': return U | mw(i.t)
        if k == 'MOVE':
            if U & i.wrs: return (U & ~i.wrs) | mw(i.s)
            return U
        if k == 'BIT':
            if U & i.wrs: return (U & ~i.wrs) | mw(i.s) | mw(i.t)
            return U
        if k == 'BITI':
            if U & i.wrs: return (U & ~i.wrs) | (mw(i.s) if i.x != 12 else 0)
            return U
        if k == 'CMP': return (U & ~i.wrs) | mw(i.s) | mw(i.t)
        if k == 'MOVC':
            r = U | mw(i.t)
            if U & i.wrs: r |= mw(i.s)
            return r
        if k == 'DSHI':
            if i.x == 60: return U & ~i.wrs
            if i.x == 56: return (U & ~i.wrs) | (mw(i.t) if U & i.wrs else 0)
            return (U & ~i.wrs) | mw(i.t)
        if k == 'DSHV': return (U & ~i.wrs) | mw(i.t)
        if k in ('DADD',):
            return (U & ~i.wrs) | ((mw(i.s) | mw(i.t)) if U & i.wrs else 0)
        if k == 'DADDI':
            return (U & ~i.wrs) | (mw(i.s) if U & i.wrs else 0)
        return U & ~i.wrs

    def br_need(s, f, j):
        i = f.ins[j]; W = f.stW.get(j, 0)
        if i.k == 'BR': return (W & ((1<<i.s) | (1<<i.t))) & ~1
        return 0

    def backward(s, f):
        ins = f.ins; units = f.units; n = len(units)
        inU = [0]*n
        f.outU = {}
        work = list(range(n)); inwork = [True]*n
        changed = set()
        entry_need = 0
        while work:
            u = work.pop(); inwork[u] = False
            j, hd = units[u]; i = ins[j]
            if f.stW.get(j) is None: continue
            if not hd:
                U = 0
                for su,kind in f.succ[u]:
                    if su is not None: U |= inU[su]
                f.outU[j] = U
                nin = s.bwd_ins(f, j, U)
            else:
                Ut = 0; Uf = 0; after = 0
                for su,kind in f.succ[u]:
                    if kind == 'F':
                        if su is not None: Uf |= inU[su]
                    elif kind == 'C':
                        Us = inU[su] if su is not None else 0
                        g = s.call_info(i) if i.k == 'JAL' else None
                        after = Us & RETS
                        Ut = Us & ~CALLER
                        if g is not None:
                            need_ret = after & g.rW
                            if need_ret & ~g.nR: g.nR |= need_ret; changed.add(g)
                            g.in_users.add(f)
                            Ut |= g.nI & f.stW_after_delay(j)
                    elif kind == 'TAIL':
                        g = s.call_info(i)
                        if g is not None:
                            need_ret = f.nR & g.rW
                            if need_ret & ~g.nR: g.nR |= need_ret; changed.add(g)
                            g.in_users.add(f)
                            Ut |= g.nI & f.stW_after_delay(j)
                    elif kind == 'RET': Ut |= f.nR & f.stW_after_delay(j)
                    elif su is not None: Ut |= inU[su]
                f.outU[j+1] = Ut | (0 if i.lik else Uf)
                f.outU[j] = after
                Ud = s.bwd_ins(f, j+1, Ut | (0 if i.lik else Uf))
                if i.lik: Ud |= Uf
                if i.k == 'JALR': Ud &= ~i.wrs
                nin = Ud | s.br_need(f, j)
            if nin != inU[u]:
                inU[u] = nin
                for p in f.pred[u]:
                    if not inwork[p]: inwork[p] = True; work.append(p)
        f.inU = inU
        ne = inU[0] & ARGS if n else 0
        return ne, changed

    def analyze(s):
        s.jt_targets = collections.defaultdict(set)
        import bisect
        for o,(t,tg,sv) in s.rel.items():
            if t == 2 and tg < CODE_END and tg not in s.fbyaddr:
                p = bisect.bisect_right(s.fstarts, tg) - 1
                if p >= 0 and tg < s.funcs[p].end: s.jt_targets[s.funcs[p].a].add(tg)
        live = [f for f in s.funcs if not f.bad and not f.hle]
        for f in s.funcs:
            f.pW = 0; f.rW = 0; f.nI = 0; f.nR = 0; f.saves = set()
            f.ret_users = set(); f.in_users = set()
            sig = WIDE_SIG.get(f.cname)
            if (f.bad or f.hle) and sig: f.nI, f.rW = sig
        for f in live:
            s.build_cfg(f)
            def mk(f):
                def stW_after_delay(j):
                    W = f.stW.get(j, 0); E = f.stE.get(j, 0)
                    s.cur_saves = f.saves
                    return s.fwd_ins(f.ins[j+1], W, E)[0]
                return stW_after_delay
            f.stW_after_delay = mk(f)
        for f in live:
            s.forward(f); f.saves = f.saves_new; f.pW = 0
        for g in s.funcs: g.pW = 0
        work = list(live); inw = set(live)
        while work:
            f = work.pop(); inw.discard(f)
            rw, ch = s.forward(f)
            if rw & ~f.rW:
                f.rW |= rw
                for c in f.ret_users:
                    if c not in inw and not c.bad and not c.hle: inw.add(c); work.append(c)
            for g in ch:
                if g not in inw and not g.bad and not g.hle: inw.add(g); work.append(g)
        work = list(live); inw = set(live)
        while work:
            f = work.pop(); inw.discard(f)
            ne, ch = s.backward(f)
            if ne & ~f.nI:
                f.nI |= ne
                for c in f.in_users:
                    if c not in inw and not c.bad and not c.hle: inw.add(c); work.append(c)
            for g in ch:
                if g not in inw and not g.bad and not g.hle: inw.add(g); work.append(g)


# --- tabla de firmas de anchura de las HLE (tercera columna de hle_list) ---
WIDE_SIG = {}


def load_hle(path):
    """Carga src/hle_list.txt y rellena WIDE_SIG. Devuelve la lista de HLE."""
    hle = [l.split()[0] for l in open(path) if l.strip() and not l.startswith('#')]
    for l in open(path):
        p = l.split()
        if len(p) >= 3 and not l.startswith('#'):
            WIDE_SIG[p[0]] = (int(p[1], 0), int(p[2], 0))
    return hle
