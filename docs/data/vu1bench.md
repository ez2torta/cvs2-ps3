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

## Pendiente

- Medir lo mismo en la PPU (el paquete v8 ya lo incluye).
- Multiplicar por las instrucciones VU1 reales por frame de una escena 3D
  (aun no se llega a una partida: falta la cadena IOP/SIF y el resto de la
  entrada) para cerrar el umbral de 6 ms de 1.8.
- El decodificador GIF de `gs.c` sigue sin portar; este banco solo cubre VU1.
