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
{ extern volatile uint32_t plat_trans_n0; plat_trans_n0 = (uint32_t)r[2]; }   /* DIAG */
goto L00121b98;'''
    if old in s:
        s = s.replace(old, new, 1)
        # DIAG: ultimo valor del contador n en el decremento (lo imprime el watchdog)
        old2 = '''L00122720:
wr32(ADDR(29,272), (uint32_t)r[2]);
'''
        new2 = '''L00122720:
wr32(ADDR(29,272), (uint32_t)r[2]);
{ extern volatile uint32_t plat_trans_n; plat_trans_n = (uint32_t)r[2]; }   /* DIAG */
'''
        if old2 in s:
            s = s.replace(old2, new2, 1)
        else:
            sys.stderr.write('diag_trans: no encontrado el decremento (L00122720)\n')
        open(p, 'w').write(s)
        patched += 1
    break
# DIAG: LZSS (fn_00122cd0) con rango vacio (tabla de transicion sin cargar):
# el do-while daria la vuelta a 2^32 bytes; en la PPU pasa de 20 s y salta el watchdog.
for p in glob.glob('build/emit_c/src/fn_*.c'):
    s = open(p).read()
    old = 'plat_check_sp(0x00122cd0);\ngoto L00122cd0;'
    if 'void fn_00122cd0(void)' in s and old in s:
        s = s.replace(old, 'plat_check_sp(0x00122cd0);\nif ((uint32_t)r[6] <= (uint32_t)r[5]) { plat_ret_pc(0x00122d64); return; }   /* DIAG */\ngoto L00122cd0;', 1)
        open(p, 'w').write(s)
        sys.stderr.write('diag_trans: LZSS parcheado\n')
        break
if not patched:
    sys.stderr.write('diag_trans: no encontrado fn_001219d0 (¿ya parcheado?)\n')
    sys.exit(0)
sys.stderr.write('diag_trans: parche aplicado a %s\n' % p)
PY
