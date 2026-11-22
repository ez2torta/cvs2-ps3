#!/bin/sh
# PARCHE DE DIAGNOSTICO (no es el port).
#
# flTransSS (0x1219d0) lee el numero de sprites de un flujo que en nuestra
# emulacion llega vacio (base 0x013666c0, nadie escribe ahi) y saca count = 0.
# Como el bucle es `while (--n != 0)`, con 0 da la vuelta a 2^32 y el juego se
# queda ~40 minutos por transicion.
#
# Este parche fuerza count = 1 cuando vale 0, solo para poder seguir midiendo
# (la transicion es cosmetica).  Se aplica sobre el C generado, asi que hay que
# ejecutarlo DESPUES de ps3/emit_c.py y ANTES de compilar.  El build lo hace
# solo con CVS2_DIAG_TRANS=1.
#
# Uso manual:
#   python3 ps3/emit_c.py --files 100 && sh scripts/diag_trans.sh
set -e
cd "$(dirname "$0")/.." || exit 1
python3 - <<'PY'
import glob, sys
patched = 0
for p in glob.glob('build/emit_c/src/fn_*.c'):
    s = open(p).read()
    if 'void fn_001219d0(void)' not in s:
        continue
    old = '''wr32(ADDR(29,272), (uint32_t)r[2]);
goto L00121b98;'''
    new = '''wr32(ADDR(29,272), (uint32_t)r[2]);
if (r[2] == 0) wr32(ADDR(29,272), 1);   /* DIAG: flTransSS count 0 */
goto L00121b98;'''
    if old in s:
        open(p, 'w').write(s.replace(old, new, 1))
        patched += 1
    break
if not patched:
    sys.stderr.write('diag_trans: no encontrado fn_001219d0 (¿ya parcheado?)\n')
    sys.exit(0)
sys.stderr.write('diag_trans: parche aplicado a %s\n' % p)
PY
