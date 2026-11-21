# Emisión completa en C y compilación x86 (tarea 1.6)

Fecha: 2026-11-21. Upstream r16. ELF de entrada: `build/psp_work/build/SLUS_pp.elf` (mismo que la línea base).
Imagen: `ps3dev-latest` (gcc x86 13.3, make) vía `scripts/dk`.

## Comando

    python3 ps3/emit_c.py --files 100
    scripts/dk make -C build/emit_c -j4 game

## Resultados

| Medida | Valor |
|---|---|
| Funciones totales | 13 902 |
| Traducidas a C | **13 105** |
| HLE (envoltorio a `hle_*`) | 609 |
| Stubs no traducibles (envoltorio `rt_unimpl`) | 188 |
| Fallos del backend C | **0** |
| Archivos `.c` de funciones | 100 (+ `hle.c`, `hle_stubs.c`, `dispatch.c`, `runtime.c`, `main.c`) |
| Líneas de C generadas | 1 831 513 |
| Tamaño del fuente C | 35,4 MB (35 427 091 bytes) |
| Tiempo de emisión (Python) | 6,8 s |
| Tiempo de compilación + enlace (`-O1 -j4`) | 63 s |
| Tamaño del binario de enlace | 16 MB |
| Errores/warnings de compilación | 0 errores |

El binario enlaza con `main()` vacío y stubs `hle_*` vacíos: sirve para medir y comprobar que
todos los símbolos resuelven, **no** para ejecutar el juego (eso es la tarea 1.7).

## Qué se ha añadido al backend C

- Llamadas `JAL`, `JALR`, `J` y `JR` indirectos: `guest_call(addr)` con tabla ordenada de las
  13 902 entradas y búsqueda binaria; los no encontrados van a `rt_unimpl`.
- HLE: envoltorio `fn_<addr>` que llama a `hle_<nombre>` (ABI real pendiente de 1.7).
- Stubs no traducibles: envoltorio `rt_unimpl(addr)`.
- FPU: `lwc1/swc1`, `mfc1/mtc1/cfc1/ctc1`, `add.s/sub.s/mul.s/div.s/abs.s/mov.s/neg.s`,
  `sqrt.s`, `rsqrt.s`, `madd.s/msub.s` (con ACC), `cvt.s.w`, `trunc.w.s` y las 16 comparaciones
  `c.*.s` que fijan el bit de condición; `BC1` usa ese bit.
- `break` se emite como no-op (aparece en las rutinas de división de la libc del juego).

## Limitaciones conocidas (no bloquean 1.6)

1. **ABI de HLE**: los stubs no pasan argumentos. En 1.7 hay que generar envoltorios que lean
   `r[4..7]`/`fpr` y llamen a la función nativa con los tipos correctos.
2. **JAL a una etiqueta local** se emite como salto (no se modela el retorno a `pc+8`). No se
   observó en la muestra de difftest; conviene contarlo en 1.7.
3. **Caída de una función en la siguiente** (fallthrough sin `JR`): la emisión termina con
   `return` en `f.end`. El orden de `gameorder.txt` de PSP resolvía esto; en C habrá que unir
   esos grupos o replicar el fallthrough.
4. **`main()` no arranca el guest**: el binario solo prueba el enlace. La ejecución real necesita
   la capa `plat_*` y el cargador de datos (1.7).
5. `-O1` es una elección de compromiso para medir. La compilación a `-O2` de 1,8 M de líneas
   queda para cuando haya rendimiento que medir.
