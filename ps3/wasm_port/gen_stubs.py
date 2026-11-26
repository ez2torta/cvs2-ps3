#!/usr/bin/env python3
"""Emits C stubs for every import wasm2c declares (w2c_env_*, w2c_wasi__snapshot__preview1_*) that the harness does
not define itself (names listed in the second argument, one per line)."""
import re, sys
hdr = open(sys.argv[1]).read()
mine = set(open(sys.argv[2]).read().split())
out = ['#include "cvs2.h"', 'typedef uint32_t u32_; ']
for m in re.finditer(r'^(u32|void) (w2c_(env|wasi__snapshot__preview1)_(\w+))\(struct (\w+)\*((?:, \w+)*)\);', hdr, re.M):
    ret, name, mod, fn, st, args = m.groups()
    if name in mine:
        continue
    n = len([a for a in args.split(',') if a.strip()])
    params = ', '.join(['struct %s* i' % st] + ['%s a%d' % (a.strip(), k) for k, a in enumerate(x for x in args.split(',') if x.strip())])
    val = '0' if mod == 'env' else ('8' if 'prestat' in fn else '52')     # WASI: EBADF for the preopen scan, else ENOSYS
    body = 'return %s;' % val if ret == 'u32' else ''
    out.append('%s %s(%s) { (void)i; %s }' % (ret, name, params, body))
print('\n'.join(out))
