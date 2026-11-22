/* Emulacion de las colas DMA del EE (tarea 1.8 / 2.1).
 *
 * El juego construye cadenas DMA en la scratchpad y las lanza con
 * sceDmaSend.  Aqui se recorren las etiquetas y se separan los canales:
 * VIF1 (1) lleva microcodigo/paquetes para la VU1 y GIF (2) los paquetes
 * del GS.  De momento el modulo solo cuenta el trafico; el interprete VU1 y
 * el decodificador GIF se engancharan en vif_* / gif_*.
 *
 * Las direcciones de las etiquetas usan el bit 31 para marcar scratchpad
 * (la PS2 entrega 0x70000000, el juego lo lanza como 0xf0000000).
 */
#ifndef CVS2_DMA_H
#define CVS2_DMA_H

#include <stdint.h>

/* Handle opaco que devuelve sceDmaGetChan; codifica el canal en bits 12-15. */
uint32_t dma_get_chan(int ch);
int dma_chan_of(uint32_t handle);

/* Recorre una cadena DMA lanzada por sceDmaSend(chan, tag). */
void dma_send(uint32_t handle, uint32_t tag);

/* Contadores acumulados y una linea de resumen. */
struct dma_stats {
    uint32_t sends[16], tags[16], bytes[16];
    uint32_t vif_words, vif_mpg, vif_mpg_words, vif_mscal, vif_unpack[16];
    uint32_t vif_direct, vif_stmask, vif_strow, vif_stcol, vif_other;
    uint32_t gif_packets, gif_words, gif_regs, gif_image, gif_packed, gif_other;
    uint32_t bad_tags;
};
extern struct dma_stats dma_stat;
void dma_report(char *out, int n);
void dma_reset_stats(void);

/* Traza cruda opcional (CVS2_DMA_DUMP=fichero). Solo para depurar. */
void dma_dump_enable(const char *path);
void dma_dump_close(void);

#endif
