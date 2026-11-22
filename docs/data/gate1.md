# Compuerta 1.8: benchmark de la PPU en PS3

Fecha: 2026-11-21. Paquete preparado; **medición pendiente de ejecutar en hardware**.

## Qué se mide

El juego real (`SLUS_202.46`) arranca con el backend C y corre su bucle de frames **sin dibujar**
(`gfx_stub`). `plat_frame` cuenta los frames y, al llegar a 300, para y escribe el resultado.

El reloj arranca en el **primer `flFlip`** para no incluir el arranque; los 300 frames son de bucle.

Esto mide la **lógica del juego + runtime C + stubs HLE** en la PPU. No mide VU1/GS reales
(no hay emulación de GS todavía): esa parte de la compuerta sigue pendiente de la Fase 2/5.

## Compilar

    scripts/build_ps3_bench.sh
    # genera:
    #   build/ps3_bench/bench.elf       (PPU, PSL1GHT)
    #   build/ps3_bench/EBOOT.BIN       (SELF)
    #   build/ps3_bench/cvs2_bench.pkg  (instalable con HEN)

El `.pkg` usa `TITLE_ID=CVS2BEN01`, contenido `UP0001-CVS2BEN01_00-...` y el icono por defecto de
PSL1GHT.

## Diagnóstico si la pantalla sigue negra

La pantalla negra es normal (no hay gfx). Para saber si el proceso arranca, la v3 escribe
breadcrumbs con llamadas `sysLv2FsOpen` (sin depender de `fopen`) en:

    /dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt
    /dev_hdd0/tmp/cvs2_bench.txt
    /dev_hdd0/cvs2_bench.txt
    /dev_usb000/cvs2_bench.txt

El archivo es **acumulativo** (la primera linea trunca, las demas se anaden). Orden esperado:
`main-enter`, `mem-set`, `hw-seeded`, `guest-loaded`, `gfx`, `mem-bench`, `started`,
`frame-progress` en los frames 1/5/10, `running` cada 30 frames y el resultado final.
Ademas un hilo watchdog escribe `alive frames=... calls=... fn=... ra=... sp=...` cada segundo,
asi que aunque el juego se cuelgue se ve donde esta.

Si no aparece **ni `main-enter`**, el `.pkg` no está arrancando (o el BSS de 69 MB no se puede
cargar). En ese caso instala `build/ps3_bench/cvs2_probe.pkg` (TITLE_ID `CVS2PRO01`), una sonda
mínima que solo escribe `probe-ok` en los mismos sitios. Si la sonda tampoco escribe, el problema
es del lanzador/.pkg de HEN, no del port.

La v5 registra cada HLE nuevo, cada `sceIoOpen` con su ruta y los primeros `flMemset` con sus
argumentos, para diagnosticar bucles de inicializacion.

La v7 devuelve un handle no nulo en `ADXF_OpenAfs`/`ADXF_Open` (sin eso `LoadBin`
reintentaba AFS para siempre).

La v9 procesa las colas DMA reales. En PS3 se quedaba en `flPS2DmaWait` porque
el pool del juego vive en `0x06a00040` y el benchmark solo tenia 64 MB: la v10
sube la RAM de guest a 128 MB (`GUEST_RAM=0x08000000`).

La v6 implementa en PS3 `sbrk`, `memset`, `strlen`, `strcpy`, `strcmp`, etc. (eran stubs que
devolvian 0). Sin eso, el `malloc(24 MB)` de `flInitialize` fallaba, imprimia "failed to
allocate memory" y `main` reintentaba para siempre.

**Importante:** la PS3 es big-endian; a partir de la v3 `runtime.h` hace el cambio de bytes de
los accesos al guest (`CVS2_GUEST_BSWAP`). La v1/v2 leían las palabras invertidas y podían colgarse.

## Ejecutar en la PS3

1. Copia `build/ps3_bench/cvs2_bench.pkg` a un USB.
2. Instálalo desde el gestor de paquetes de HEN (o copia `EBOOT.BIN` a
   `/dev_hdd0/game/CVS2BEN01/USRDIR/` si usas un lanzador de homebrew).
3. Ejecuta **CvS2 PS3 Bench**.
4. El resultado se escribe en dos sitios (y por stdout):

       /dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt
       /dev_hdd0/tmp/cvs2_bench.txt

   Al arrancar escribe `started`; cada 30 frames escribe `running frames=...`; al terminar,
   la linea final con `ms_frame`.

   Línea esperada:

       frames=300 calls=... calls_frame=... total_us=... us_frame=... ms_frame=... fault=0

También imprime un micro-benchmark de la capa de memoria:

    [bench] mem: X ns por palabra leida (262144 palabras)

## Resultado en hardware (2026-11-21)

PS3 real con HEN, `cvs2_bench_v7.pkg`, backend C `-O2`:

```text
frames=300 calls=242097 calls_frame=786.8 total_us=480673 us_frame=1602.2 ms_frame=1.602 fault=0
```

| Medida | Umbral | Resultado |
|---|---|---|
| Lógica del juego por frame | < 8 ms | **2,497 ms con DMA real: PASA** |
| VU1 + GS por frame | < 6 ms | **VU1 interprete PPU: 214,7 ns/instr**; 6 ms = ~27 900 instr/frame, insuficiente |
| Frame completo | < 16,6 ms con 2 ms de margen | pendiente de VU1/GS |

Margen: con el presupuesto de 16,6 ms quedan **14,1 ms**; si VU1+GS costara los 6 ms del
umbral, el frame saldría en **8,5 ms**. La lógica deja margen.

La media de 2,497 ms es con el camino DMA/VIF/GIF real (v13); la v7 daba 1,602 ms
porque `sceDmaSend`/`flPS2DmaWait` eran stubs. Ver `docs/data/gate1_result.txt`.

Con este dato, el **backend C es viable** y no hay urgencia de pasar a PPC64 (ADR 0002); se
revisa si VU1/GS o el backend RSX consumen el margen.

## VU1 en PS3 (v9, 2026-11-22)

El banco de `docs/data/vu1bench.md` ejecuta el kernel plano del programa VU1 mas
largo (600 instrucciones) en la PPU:

    FLAT_Vu1Code_0032_0002  ns/instr=214.70  ns/run=128821

El interprete de VU1 en la PPU solo cabe **~27 900 instrucciones VU1 por frame**
en los 6 ms del umbral.  Es insuficiente para una escena 3D: el interprete en
PPU **no es viable**.  El siguiente paso es medir el camino nativo de
`tools/vurec.py` (`VU_VFPU`) o moverlo a SPU; la logica del juego (1,602 ms)
sigue pasando.

## Notas de interpretación

- El bucle corre con HLE fijas (SIF/MC/ADX devuelven valores constantes), así que el trabajo por
  frame es representativo de la lógica, no de la inicialización completa.
- El reloj arranca en el primer `flFlip`; no incluye `flInitialize` ni la carga inicial.
- La media de 1,602 ms incluye el calentamiento de los primeros frames (empezó en ~2,9 ms y
  bajó a ~1,6 ms); una segunda ejecución con más frames puede dar una mediana algo menor.
- La memoria del guest son 64 MB (`GUEST_RAM=0x04000000`) y las páginas de hardware
  (`0x10000000..`) se mapean a 2 MB aparte (`CVS2_HW_PAGE`).
- El binario usa `-O2 -mcpu=cell -mhard_float -mno-altivec`, como el resto de homebrew de la PS3.
