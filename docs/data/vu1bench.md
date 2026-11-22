# Banco del interprete VU1 (tarea 2.3)

Mide el coste por instruccion del interprete de `upstream/src/vu1.c` sin
dibujar y sin usar los caminos nativos (`VU_VFPU` desactivado).

## Como funciona

- `scripts/gen_vu1_code.py` lee los programas `Vu1Code_*` del ELF del usuario
  con `upstream/tools/vurec.py` y escribe `build/vu1bench/vu1code.inc`
  (dato del juego: no se versiona).
- `ps3/vu1bench/run.c` sube cada programa a la memoria de microcodigo con
  `vu1_mpg` y ejecuta `vu1_mscal(0)` N veces.
- `FLAT_<programa>` es el programa mas largo con las ramas y los bits E
  sustituidos por NOP y un unico E al final.  Asi se ejecutan todas las
  instrucciones del kernel real y se mide ns/instruccion sin depender de los
  datos de entrada.
- `ps3/bench_ps3` lo ejecuta antes del benchmark del juego y escribe las lineas
  `vu1 ...` en `cvs2_bench.txt`.

## Medida x86 (host, 2026-11-22)

`./build/vu1bench/vu1bench 2000`:

    FLAT_Vu1Code_0032_0002 n=599 runs=2000 instr=1200000
    instr/run=600.0 ns/instr=29.60 ns/run=17759

Orden de magnitud: **~30 ns por instruccion VU1** en x86 con `-O2`.  Las
ejecuciones normales de los programas (entrando por la direccion 0) terminan
en 10-20 instrucciones porque ese es un kernel de inicializacion; el coste
representativo es el del kernel plano.

## Medida en PS3 real (v9, PPU)

`cvs2_bench_v9.pkg`, mismas 500 ejecuciones:

    vu1 FLAT_Vu1Code_0032_0002 n=599 runs=500 instr=300000
    instr/run=600.0 ns/instr=214.70 ns/run=128821

Los kernels pequenos (entrando por la direccion 0) salen a 144-193 ns por
instruccion, pero ahi domina el coste fijo de `vu1_mscal` (8-20 instrucciones
por ejecucion). El dato representativo es **214,7 ns/instruccion** en la PPU,
unas 7 veces mas lento que x86 (~30 ns).

## Consecuencia para la compuerta 1.8

Con el umbral de 6 ms para VU1+GS, el interprete en la PPU solo permite:

    6 ms / 214,7 ns = ~27 900 instrucciones VU1 por frame

Eso es muy poco para una escena 3D (un personaje ya son decenas de miles de
instrucciones). **El interprete de VU1 en la PPU no es viable para 60 fps.**

Siguiente camino: usar la traduccion nativa que ya genera `tools/vurec.py`
(`VU_VFPU`, la que usa el build de PSP) tambien en PS3, o mover el interprete a
una SPU. Ambas cosas hay que medirlas antes de cerrar 1.8.

## Pendiente

- Medir el camino nativo de `vurec` en la PPU.
- Contar las instrucciones VU1 reales por frame de una escena 3D (aun no se
  llega a una partida: falta la cadena IOP/SIF y el resto de la entrada).
- El decodificador GIF de `gs.c` sigue sin portar; este banco solo cubre VU1.
