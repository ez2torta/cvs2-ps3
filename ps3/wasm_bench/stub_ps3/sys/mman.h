/* PSL1GHT no tiene sys/mman.h; con WASM_RT_USE_MMAP=0 el runtime de wasm2c no llama a mmap. */
#ifndef WB_MMAN_H
#define WB_MMAN_H
#include <stddef.h>
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_PRIVATE 2
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void *)-1)
void *mmap(void *, size_t, int, int, int, long);
int munmap(void *, size_t);
int mprotect(void *, size_t, int);
#endif
