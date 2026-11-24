#ifndef CVS2_FLNATIVE_H
#define CVS2_FLNATIVE_H
/* Funciones de la capa fl del juego escritas a mano en VU0/MMI que el
 * recompilador no traduce (upstream/src/hle_list.txt las marca con ! % o sin
 * prefijo).  Devuelve 1 si `name` es una de ellas y ya se ejecuto; NO toca
 * ningun registro salvo la salida (f0 en flSqrt), igual que el thunk de PSP
 * que conserva todos los registros caller-saved. */
int fl_native_hle(const char *name);
int vu0_native(uint32_t addr);   /* sceVu0*, por direccion; 1 si lo atendio */
#endif
