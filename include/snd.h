#ifndef CVS2_SND_H
#define CVS2_SND_H
/* Audio: mezclador a 48 kHz, musica ADX en streaming y voces VAG (efectos).  Portado de upstream/src/snd.c
 * (backend PSP) a plat_file + hilos portables; salida: cellAudio en PS3, fichero WAV (CVS2_WAV) en PC. */
#include <stdint.h>
#include "plat.h"

#define SND_VOICES 48
extern int snd_on;
extern volatile unsigned char snd_voice_busy[SND_VOICES];

void snd_init(void);
void snd_shutdown(void);
uint32_t snd_time_ms(void);                     /* reloj de audio (muestras entregadas) */
void snd_stats(char *buf, int n);

/* musica ADX: f es un handle propio (lo cierra el stream); base/size acotan el fichero dentro de la particion AFS */
void snd_music_start(plat_file *f, uint32_t base, uint32_t size, int id);
void snd_music_stop(void);
void snd_music_pause(int on);
void snd_music_mono(int on);
void snd_music_vol_db10(int db10);
int  snd_music_stat(void);                      /* 0 parado, 3 sonando, 5 terminado (valores ADXT_STAT) */

/* voces de efectos */
void snd_key_on(int v, const unsigned char *vag, int nbytes, int step, int vl, int vr);
void snd_key_off(int v, int release_ms);
void snd_voice_vol(int v, int vl, int vr);
void snd_voice_pitch(int v, int step);

/* HLE (plat/snd_hle.c): 1 si atendio la llamada */
int snd_hle(const char *name);
#endif
