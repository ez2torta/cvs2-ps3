"""Constantes de layout compartidas por el frontend y los backends.

Estas son las del build de PSP fijado (r16) y las que usa el backend Allegrex
para reproducir `baseline/game.S`. Un backend de PS3 tendrá su propio layout
(secciones, mapa de memoria y `$gp` no aplican fuera de PSP).

No editar `upstream/`: este archivo es parte del port (`ps3/`).
"""

# --- layout del guest (comun a todos los backends) -------------------------
CODE_END = 0x36b048
SPLIT    = 0x3efc70
GP_OLD   = 0x3f7c70
D_A      = 0x08A00000
D_B      = D_A + 0x10000
GP_DELTA = 0x4000
GP_NEW   = GP_OLD + D_B - GP_DELTA
SHADOW   = GP_NEW - 0x8000
assert SHADOW >= SPLIT + D_A and SHADOW + 0x400 <= SPLIT + D_B

# --- palabras sombra / scratch del backend Allegrex -----------------------
def UH(r, k=1): return -0x8000 + r*16 + 4*k      # offset $gp de la sombra k de r
SCR0, SCR1, SCR2, SCR3 = -0x8000+0x200, -0x8000+0x204, -0x8000+0x208, -0x8000+0x20c
HI1, LO1, ACC, FSCR0, FSCR1 = -0x8000+0x210, -0x8000+0x214, -0x8000+0x218, -0x8000+0x21c, -0x8000+0x220

# --- registros y mascaras de convencion de llamada ------------------------
AT, V0, V1, RA, SP, GP = 1, 2, 3, 31, 29, 28
ARGS = 0xFF0
CALLER = (1<<1)|(1<<2)|(1<<3)|ARGS|(0xF<<12)|(1<<24)|(1<<25)
CALLEE = (0xFF<<16)|(1<<30)|(1<<31)|(1<<28)
RETS = (1<<2)|(1<<3)

FASTASM = ('flmatMul', 'apply_mat')

def sx(v): return (v ^ 0x8000) - 0x8000

# --- paginas falsas de hardware (especifico de PSP) -----------------------
HW_EE = 0x04180000
UNCACHED = ('flPS2DmaInterrupt', 'flPS2DmaSend', 'mceStorePwd', 'mceIntrReadFixAlign', 'mceGetInfoApdx')
HWFORCE = {'flFlip': (0x1200,), 'flps0F00': (0x7000,)}
HWMAP = {0x1000: HW_EE >> 16, 0x1001: (HW_EE >> 16) + 1, 0x1200: (HW_EE >> 16) + 2, 0x7000: 0x0001}
