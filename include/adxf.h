#ifndef CVS2_ADXF_H
#define CVS2_ADXF_H

/* Implementa las HLE ADXF_* sobre plat_file y M/r.
   Devuelve 1 si ha reconocido la funcion (y deja el resultado en r[2]). */
int adxf_hle(const char *name);

#endif
