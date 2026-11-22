/* Interfaz de plataforma del port (tarea 1.7).
 *
 * El runtime del juego y las HLE no deben llamar a APIs de PSP ni de PS3
 * directamente. Todo pasa por plat_*; la implementacion de x86 vive en
 * plat/pc/ y la de PS3 en plat/ps3/ (Fase 3).
 */
#ifndef CVS2_PLAT_H
#define CVS2_PLAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- log y errores ------------------------------------------------------ */
void plat_log(const char *fmt, ...);
void plat_fatal(const char *fmt, ...);
extern int plat_verbose;
void plat_status(const char *msg);
void plat_start_watchdog(void);

/* --- interrupciones ------------------------------------------------------ */
void plat_set_intc(int cause, uint32_t handler);   /* AddIntcHandler */
void plat_invoke_vblank(void);                     /* ejecuta el handler del cause 2 */

/* --- tiempo -------------------------------------------------------------- */
uint64_t plat_time_us(void);          /* monotono, microsegundos */
void     plat_sleep_us(uint64_t us);

/* --- memoria ------------------------------------------------------------- */
void *plat_mem_alloc(size_t n);
void  plat_mem_free(void *p);
size_t plat_mem_available(void);

/* --- ficheros ------------------------------------------------------------ */
typedef struct plat_file plat_file;
plat_file *plat_file_open(const char *path, int write);
int        plat_file_read(plat_file *f, void *buf, int n);
int        plat_file_write(plat_file *f, const void *buf, int n);
long       plat_file_seek(plat_file *f, long off, int whence);
long       plat_file_size(plat_file *f);
void       plat_file_close(plat_file *f);

/* Ruta de la imagen ISO del disco, o NULL si la plataforma no la define.
   La usa la capa CD/DVD (plat/cd.c) antes de sus rutas por defecto. */
const char *plat_cd_image(void);

/* 1 si la plataforma ve los datos del disco (AFS); en PS3 ademas permite
   subir el numero de frames objetivo para llegar a una escena 3D. */
int plat_data_present(void);
int plat_frame_goal(int def);

/* --- hilos / semaforos --------------------------------------------------- */
typedef int plat_thread;
typedef int plat_sema;
plat_thread plat_thread_create(const char *name, void (*fn)(void *), void *arg);
int         plat_thread_start(plat_thread t);
int         plat_thread_join(plat_thread t);
void        plat_thread_exit(void);
int         plat_thread_id(void);
plat_sema   plat_sema_create(int initial);
int         plat_sema_wait(plat_sema s);
int         plat_sema_signal(plat_sema s);

/* --- redimension de la ventana / salida ---------------------------------- */
int  plat_should_quit(void);
void plat_request_quit(void);

#ifdef __cplusplus
}
#endif

#endif
