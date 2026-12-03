#!/usr/bin/env python3
"""Genera ps3/wasm_port/lab_offsets.h con los offsets de PLAYER_WORK (PW_*) y SYSTEM_WORK (SY_*), leidos de los
comentarios `/* 148: ...` de la decompilacion.
Uso: python3 tools/lab/gen_offsets.py build/gib/repo/include/pl_work.h build/gib/repo/include/system.h ps3/wasm_port/lab_offsets.h"""
import re
import sys

FIELD = re.compile(r"\s*[A-Za-z_][\w\s\*\(\)]*?[\s\*]\(?\s*\*?(\w+)\s*(?:\[[^\]]*\])?\s*\)?\s*(?:\([^)]*\))?\s*;\s*/\*\s*([0-9a-f]{3}):")


def scan(path, struct, prefix, out):
    text = open(path, encoding="utf-8", errors="replace").read()
    m = re.search(r"typedef struct %s \{(.*?)\n\} %s\s*;" % (struct, struct), text, re.S)
    if not m:
        sys.exit("no encuentro %s en %s" % (struct, path))
    seen = set()
    for line in m.group(1).splitlines():
        mm = FIELD.match(line)
        if mm and mm.group(1) not in seen:
            seen.add(mm.group(1))
            out.append("#define %s_%s 0x%s" % (prefix, mm.group(1), mm.group(2)))
    return len(seen)


def main():
    pl_h, sys_h, dst = sys.argv[1:4]
    out = ["/* generado por tools/lab/gen_offsets.py desde pl_work.h y system.h: no editar */"]
    a = scan(pl_h, "PLAYER_WORK", "PW", out)
    b = scan(sys_h, "SYSTEM_WORK", "SY", out)
    open(dst, "w").write("\n".join(out) + "\n")
    print("PLAYER_WORK: %d campos, SYSTEM_WORK: %d campos" % (a, b))


main()
