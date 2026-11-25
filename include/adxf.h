#ifndef CVS2_ADXF_H
#define CVS2_ADXF_H

/* Implementa las HLE ADXF_* sobre plat_file y M/r.
   Devuelve 1 si ha reconocido la funcion (y deja el resultado en r[2]). */
int adxf_hle(const char *name);

/* 1 si hay al menos una particion AFS cargada (es decir, hay datos del disco
   accesibles).  Se usa para decidir si se activa la capa real o se dejan los
   stubs: en PS3 sin datos el benchmark se comporta como antes. */
int adxf_has_data(void);

/* Abre un handle propio sobre la particion AFS ptid y devuelve la posicion (base) y tamano del fichero flid. */
#include <stdint.h>
#include "plat.h"
int adxf_stream_file(int ptid, int flid, plat_file **f, uint32_t *base, uint32_t *size);

#endif
