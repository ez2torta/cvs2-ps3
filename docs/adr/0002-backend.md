# ADR 0002: backend del recompilador

- Estado: aceptado (2026-11-20)
- Tarea: `ROADMAP.md` 1.4
- Depende de: `PHASE0-REPORT.md` §3, ADR 0001

## Contexto

El R5900 del PS2 y la PPU de la PS3 son ambos de 64 bits. El recompilador actual (r16) traduce a Allegrex, que es de
32 bits, y por eso arrastra un modelo de "palabras sombra" en `$gp` para reconstruir las mitades altas de los
registros. Ese modelo es la mayor fuente de complejidad y de fallos del port.

El análisis de `recomp.py` (decodificar, CFG, vivacidad, propagación de anchura) es reutilizable tal cual
(`PHASE0-REPORT.md` §3). Solo hay que reescribir la emisión (líneas 534-1173 de upstream).

Datos medidos:

- 13 105 funciones recompiladas, 590 264 instrucciones.
- 7,8 % LD/SD (64 bits), 4,15 %+3,63 % ya en ese grupo; 12,9 % LQ/SQ (128 bits) y MMI (`0x1c` 36 470, `0x1e` 22 400,
  `0x1f` 19 447).
- La PPU tiene VMX (128 bits) y 3,2 GHz, pero es in-order.
- La meta es **60 fps o nada** (decisión del usuario).

## Decisión

1. **Backend de producción: PPC64 directo** (`ps3/backend_ppc64.py`), generando ensamblador PPC64 con un registro
   nativo de 64 bits por registro R5900 (`r0..r31` mapeados a registros PPC no volátiles/volátiles según el ABI),
   registros de 128 bits en VMX y memoria del guest mediante los accesores de ADR 0001.
2. **Backend C (`ps3/backend_c.py`) solo para validación en x86**: misma semántica, `uint64_t r[32]`, difftests y
   depuración con gdb/ASan.
3. El backend Allegrex de upstream se conserva como referencia (`ps3/frontend/backend_allegrex.py`) y como test de
   regresión del frontend: debe reproducir `baseline/game.S` byte a byte (tarea 1.3).
4. La compuerta de la Fase 1.8 se mide **primero con C** (más rápida de sacar y de perfilar) y **después con PPC64**.
   Si C ya cumple los umbrales, PPC64 se usa igualmente para producción por margen; si C no cumple y PPC64 sí, se
   sigue; si ninguno cumple, se cancela (plan §8).

## Comparativa

| Criterio | C portable | PPC64 directo |
|---|---|---|
| Corrección inicial | alta (fácil de leer) | media (ABI, delay slots, 128 bits) |
| Depuración | gdb, ASan, x86 | gdb remoto / logs en PS3 |
| Rendimiento esperado | 1x (referencia) | 2x a 6x |
| Palabras sombra | no hacen falta (`uint64_t`) | no hacen falta (registros nativos) |
| LQ/SQ y MMI | structs y helpers C | VMX + instrucciones nativas |
| Coste de compilación | alto (millones de líneas) | bajo (un `.S` grande) |
| Riesgo de orden de bytes | mismo (ADR 0001) | mismo (ADR 0001) |

El C no se descarta: es el vehículo de los difftests de la tarea 1.2/1.5 y de la primera compuerta. Pero no es el
backend con el que se pretende llegar a 60 fps.

## Consecuencias

- La tarea 1.5 (backend C) sigue siendo necesaria: valida la semántica antes de escribir PPC64.
- La tarea 1.6 se hace dos veces: emisión C completa (validación) y emisión PPC64 completa (producción).
- El frontend debe exponer la información que necesita PPC64 (clases, CFG, vivacidad, delay slots, `likely`) sin
  asumir 32 bits. En concreto, la vivacidad de mitades altas (`nI`, `rW`, `pW`, `nR`) queda **desactivada** en los
  backends de 64 bits.
- Presupuesto: lógica < 8 ms/frame; VU1+GS < 6 ms; total < 16,6 ms con 2 ms de margen (plan §8).
