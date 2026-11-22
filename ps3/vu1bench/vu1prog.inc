/* Banco de VU1: sin programas nativos (vu1_native = 0).  En el build real
 * lo genera tools/vurec.py y se compila dentro de vu1.c. */
struct vuprog { u32_ src; int (*fn)(int); int first, count; u32_ sum; const char *name; int state, segs; u32_ seg_src[8]; int seg_n[8]; u32_ prof_us, prof_runs, prof_instr; int direct; };
static struct vuprog vuprogs[1];
