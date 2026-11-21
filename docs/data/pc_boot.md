# Arranque del guest en x86 (tarea 1.7)

Fecha: 2026-11-21. Upstream r16. Ejecutable: `build/cvs2_pc` (gcc x86, `-O1`), memoria del guest plana de
0x12100000 bytes.

## Comando

    scripts/build_pc.sh                 # emite, compila y ejecuta 15 s
    CVS2_MAX_CALLS=3000000 scripts/dk sh -c 'timeout 20 ./build/cvs2_pc'

El límite `CVS2_MAX_CALLS` hace que el runtime pare de forma determinista y salga con código 0.

## Qué hace ya

1. Lee `SLUS_202.46`, localiza la sección `main` y el símbolo `main` (`ps2_main`, 0x1450e0).
2. Copia la imagen en la memoria del guest, fija `$gp=0x3f7c70`, `$sp=0x09f00000` y `argv`.
3. Entra en `ps2_main` y ejecuta el código C traducido, con llamadas entre funciones, HLE y FPU.
4. Llega al **bucle de frames** (`flFlip`): 3 871 frames en 3 000 000 de llamadas (20 s).
5. Registra la primera llamada a cada HLE. Aparecen
   **57 nombres distintos**, entre ellos:
   `sceSifInitRpc`, `sceSifLoadModule`, `sceGsResetGraph`, `sceDmaReset`, `sceVpu0Reset`,
   `sceMcInit`, `sceMcGetInfo`, `sceMcSync`, `ADXT_Create`, `ADXF_GetPtStat`, `SdrSendReq`,
   `flvecApplyMat`, `flSqrt`, `printf`.
6. Termina de forma limpia con `[stop] frames=3871 calls=3000001 ...` (no cuelga ni corrompe la pila).

Ejemplo de traza (recortada):

    [boot] ELF /src/upstream/fs/SLUS_202.46 base=00100000 size=002f1f00 main=001450e0
    [hle] sceSifInitRpc ... ra=001350f4
    [hle] sceSifLoadModule ... a0=3c1f90   (cdrom0:\MODULES\SIO2MAN.IRX)
    ...
    [hle] sceGsResetGraph ...
    [hle] sceDmaReset ...
    [hle] sceMcInit ...
    [hle] ADXT_Create ...
    [frame] 3841 calls=2975863
    [stop] frames=3871 calls=3000001 fn=001237f0 ...

## Atajos conscientes (no son el estado final)

| Atajo | Motivo | Trabajo futuro |
|---|---|---|
| `plat_hle_call` genérico | Enlazar y arrancar sin reescribir las 609 HLE de golpe | Marshalling real de `r[4..7]`, pila y `fpr`; sustituir por las implementaciones de `src/*.c` (tarea 1.7/2.x) |
| Devoluciones fijas para SIF/ADX/MC | El IOP y la tarjeta de memoria no existen en x86 | Estado real o stubs que respeten la máquina de estados |
| `ADXT_Create` → puntero no nulo, `ADXF_GetPtStat` → 3 | Evita bucles de espera del init de audio | Backend de audio (Fase 4) |
| `sbrk`, `memset`, `strlen`, `str*` nativos | Upstream las deja como stub por MMI/syscalls | Se quedan; el C es más rápido y correcto |
| `flPS2DmaWait` nativo (pone los flags a 0) | Sin DMA/GS emulado el juego espera para siempre | Emulación de DMA o backend RSX (Fase 2/5) |
| `GS CSR (0x12001000) = 8` | Bit "idle" que `flFlip` sondea | Estado del GS real |
| `$gp=0x3f7c70` | El backend C usa direcciones del guest, no el layout PSP | Mantener; el backend PPC64 usará el mismo criterio |
| Comprobaciones `plat_sp_note`/`plat_leak`/`plat_pc` | Depuración del arranque | Se pueden compilar fuera cuando haya rendimiento que medir |

## Correcciones de backend que hicieron falta

- **Fallthrough**: 1 317 funciones no terminan en `JR`; ahora el final de la función llama a la siguiente
  (`guest_call(f.end)`) en vez de retornar.
- **Saltos indirectos**: `JR` que apuntan a una tabla de saltos dentro de la misma función usan una tabla
  de etiquetas GCC (`&&label`); antes se trataban como llamada y filtrabran 720 bytes de pila por iteración.
- **`_vfprintf_r`/`sprintf`**: el fallo anterior hacía que `adxLoadPT` agotara la pila de 32 MB.

## Lo que falta para cerrar 1.7

1. Comparar el log con el de PSP/PPSSPP (`rt_boot`) hasta el mismo punto.
2. `gfx_stub` ya existe, pero `gs.c` no está compilado: el juego no dibuja nada.
3. Sustituir los atajos de HLE por implementaciones reales, empezando por SIF, MC y ADX.
4. Medir con `CVS2_MAX_CALLS` y un punto de parada equivalente al de upstream.
