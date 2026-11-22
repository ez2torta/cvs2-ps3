/* Capa CD/DVD (libcdvd) sobre una imagen ISO9660 del disco del usuario.
 *
 * El juego no lee el "filelist" del DVCI por el sistema de ficheros: usa
 * sceCdSearchFile + sceCdRead directamente sobre el disco.  Esta capa
 * responde a esas llamadas leyendo la ISO original, de modo que el DVCI
 * encuentra PS2/0flist.dir con su LSN y tamano reales.
 */
#ifndef CVS2_CD_H
#define CVS2_CD_H

#ifdef __cplusplus
extern "C" {
#endif

/* Devuelve 1 si la llamada era de la capa CD y ya se ha respondido. */
int cd_hle(const char *name);

/* Abre/cierra la imagen (se abre sola en la primera llamada). */
int  cd_is_open(void);
void cd_open(void);
void cd_close(void);

#ifdef __cplusplus
}
#endif

#endif
