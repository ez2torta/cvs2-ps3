/*
 * coro_wasm.c  Coroutines for the wasm build: the stacks are the embedder's (wasm has no stack switching), so each
 * call is an import. The embedder keeps a C stack per coroutine and swaps wasm's shadow stack pointer with it.
 */
#include "coro.h"

#define IMPORT(n) __attribute__((import_module("host"), import_name(n)))

IMPORT("coro_self") coro* coro_self(void);
IMPORT("coro_create") coro* coro_create(void (*fn)(void*), void* arg, unsigned stack_size);
IMPORT("coro_restart") void coro_restart(coro* c, void (*fn)(void*), void* arg);
IMPORT("coro_delete") void coro_delete(coro* c);
IMPORT("coro_switch") void coro_switch(coro* to);

/* the embedder starts a coroutine by calling this export with the function and its argument */
__attribute__((export_name("coro_entry"))) void coro_entry(void (*fn)(void*), void* arg) {
    fn(arg);
}
