# Plan: transformación e iluminación de modelos en el RSX (`rd_gpu_tl`)

Fecha: 2026-11-29. Relacionado: `docs/PLAN-OPTIM-PPU.md` (perfil de China).

## Por qué

El stage de China va a 57,6-60 fps porque el juego cuesta 11-12 ms por frame, y el 65-80 % de eso es la transformación e
iluminación de modelos 3D en la CPU (`primitive`, `rd_strip`, `triangle` de `nl_obj.c`/`rd.c`; en la PPU cada carga de float
del módulo es un load-hit-store). La biblioteca de gibletto ya sabe entregar esos modelos a la GPU (la PSP, la 3DS y la MiSTer
lo usan): `rd_gpu_tl`. El back end recibe mallas (vértices y triángulos hechos una vez) y, por frame, una matriz por modelo y
una lista de grupos a dibujar.

## Experimento previo (x86, 2026-11-29, mallas solo contadas, sin dibujar)

`wasm_host.c` con `rd_gpu_tl = 1`, `rd_gpu_tl_nearclip = 1`, translúcidos sin tomar, y las tres funciones de mallas
(`rd_gpu_mesh_make/free/room`) sustituidas con `-Wl,--wrap` (rd.c define unas por defecto que devuelven -1).

- 79.000 frames de la demo: 424 mallas hechas, ninguna liberada, 1,26 M de grupos (16 por frame, máximo 113), 70 M de triángulos
  de grupos (885 por frame) que dejan de pasar por la CPU.
- Tiempo del juego (ms por frame, x86): ventana pesada 70.800-72.600: 0,28 → 0,15; ventana pesada 77.400-78.900: 0,28 → 0,15;
  ventanas ligeras: 0,17 → 0,06. Perfil de la segunda ventana pesada: 5.365 → 1.838 muestras (-66 %); de la primera, 10.550 →
  6.135 (-42 %: lo que queda es `primitive`/`triangle` de grupos que no se toman: dinámicos, translúcidos, cerca del plano
  cercano).

## Contrato (rd.h, rd_list.h, nl_obj.c)

- `rd_gpu_mesh_make(const NL_MESH*)`: id o -1. Vértices `NL_MVTX` (x y z u v nx ny nz argb, 36 bytes), índices de 16 bits (tres por
  triángulo), tramos `NL_MSPAN` (triángulos primero/cuenta, `cull` como `RD_STATE`, `flat`), caja `lo/hi`, `kind`
  (UNLIT, VTXCOL, LIT). **Los datos son transitorios** (`making` se reutiliza): el host los copia al hacerla.
  `rd_gpu_mesh_free(id)` (la malla se conserva mientras un frame que la dibuja pueda leerse), `rd_gpu_mesh_room()`.
- Por frame, en `RD_FRAME`: `puts[]` (matriz de 16 floats por modelo + `near_w`) y `groups[]` (`RD_GPU_GROUP`: malla, kind, color de
  cara `face[4]` = A R G B, `l[3]` luz en el espacio del modelo, `ambient`, `wlo/whi`, `key`...; más `put`, `state`, y `at`: los
  triángulos de su lista antes de él, o sea dónde se dibuja en el orden de la lista).
- Matriz: con (x, y, z, 1) del modelo, `W = m0 x + m4 y + m8 z + m12`, `SX = m1 x + m5 y + m9 z + m13` (la x en píxeles por W),
  `SY = m2 ... + m14`. El vértice de pantalla es (SX/W, SY/W) en píxeles de 640×480 y el 1/w del juego es 1/W.
- Iluminación (la del sombreador de la 3DS): lit: `rgb = face.rgb * (max(0, n·l) + ambient)`, `a = face.a`; vtxcol: `face * color del
  vértice`; unlit: `face`. Todo limitado a [0, 1]. Los tramos `flat` ya vienen con vértices duplicados de normal/color iguales
  (`mesh_vertex(m, a, c)`): el sombreado liso de la GPU da el mismo color plano, sin modo flat.

## Diseño

1. **Módulo (wasm_host.c)**: `rd_gpu_tl` activable (`cvs2_set_gpu_tl`), `nearclip = 1` (lo que pueda tocar el plano cercano lo sigue
   haciendo la CPU), translúcidos sin tomar al principio (`rd_gpu_tl_trans = 0`). Las tres funciones de mallas se envuelven
   (`--wrap`, en `build/gib/wlink.sh`) y llaman a imports del host: `host_gpu_mesh_make(NL_MESH*) → id` (copia al instante),
   `host_gpu_mesh_free(id)`, `host_gpu_mesh_room()`. `cvs2_rd_layout` crece con los offsets de puts/groups.
2. **rdx_build**: `puts` y `groups` leídos del frame. Los grupos se intercalan con los triángulos de su lista según `at`: un lote
   de tipo GRUPO por cada uno (mismo estado: textura, mezcla, profundidad, que los triángulos). El rango de 1/w del frame
   incluye el de los grupos (1/whi a 1/wlo).
3. **rd_rsx.c**: mallas en VRAM (un fondo de 24 MB con lista libre; la liberación se retrasa dos frames por si el GPU aún las
   lee; vértices y índices con los floats/enteros en big-endian). Un vertex program nuevo (T&L) con la matriz (3 filas), luz,
   ambiente y color de cara en constantes; los atributos de la malla (posición, uv, normal, color); salidas iguales a las del
   programa actual (posición de recorte, uv, color base en TEX1, TEX2 = 0, TEX3 = 0) para reutilizar los fragment programs.
   Recorte x = SX·(2/640) − W, y = W − SY·(2/480), w = W. Profundidad: la del CPU (`depth_of` del 1/w por los bits del float, que es
   una log2 lineal por tramos) hecha en el vertex program con `LG2`/`FLR`/`EX2` (continua, así que un `FLR` errado en una
   potencia de dos no cambia el valor). Culling por tramo (`cull` 2 y 3) con el orden de las caras que se compruebe.
4. **Comprobación**: la partida del autoplay es determinista: capturas del mismo frame con y sin `gputl` (archivo en USRDIR) y
   diferencia de imágenes; contadores de grupos y triángulos por frame en el log.

## Fases

- A. Importaciones de mallas y esquema del frame (módulo + harness x86 con una GPU nula): compila, cuenta, igual que el experimento.
- B. `rdx_build` con lotes de grupo y rango de 1/w. En x86 el visor `rdx_view` no los dibuja; se comprueba el orden de los lotes.
- C. Pool de mallas en VRAM + vertex program T&L + dibujo en `rd_rsx.c`, detrás de `gputl.txt`.
- D. Comparación de capturas con/sin; ajustes (culling, color, profundidad).
- E. Translúcidos (`rd_gpu_tl_trans`) y pasadas dobles, solo si hace falta.

## Riesgos

- Diferencias visuales (luz, profundidad, culling) hasta afinarlas; por eso `gputl.txt` y la comparación de capturas.
- La profundidad del GPU y la de la CPU deben coincidir (decorados con modelos de GPU y sprites de CPU se ordenan por ella).
- VRAM: mallas hasta 2048 vértices (72 KB) × cientos; 24 MB debería alcanzar (424 mallas en 79.000 frames de demo).
- Las mallas dinámicas (vértices que el juego mueve) siguen en la CPU: la ganancia en un stage depende de cuánto sea estático.

## Resultado en la consola (2026-12-02, releases 63 a 66, escenario de China, sesion 1v1 Kyo K contra Cammy C)

- **Funciona y es mucho mas rapido.** Con el modelo 3D en el RSX el juego pasa de 10-12 ms por frame a 4,3-5,5 ms, con 6-7 ms de margen en la espera del
  flip: 60 fps estables (con la lectura, el medidor y las cajas del entrenamiento activos). Las mallas ocupan unos 24 MB de VRAM (198-201 hechas, 0 fallidas).
- **Unico error de dibujo encontrado: el culling de caras invertido.** Sin corregirlo faltaban todos los modelos de una sola cara (marco y retratos del
  HUD, cartel amarillo y barandas del escenario) y salian rayas y placas estiradas. Con `cullflip.txt` (ahora automatico con el modo GPU,
  `rdg_set_cull_flip(1)` en `app_ps3.c`) la imagen coincide con la referencia de x86.
- **Como se comparo.** `CVS2_LAB_SESSION=1` en el arnes x86 (`lab.inc.c`) corre el mismo guion de la sesion y guarda la imagen propia del juego (CPU, sin GPU) en
  los frames 60 y 120 despues del arranque; la app de la PS3, con `sesshot.txt` en USRDIR, saca sus capturas `shot_00060_*` y `shot_00120_*` en los mismos
  frames; se recorta el cuadro 4:3 de la captura `disp` y se ponen lado a lado. La captura `soft` de la consola NO sirve de referencia con el modo GPU
  (el dibujo por software no incluye los grupos de la GPU).
- Queda: probar los demas escenarios del selector (0 a 10) en busca de errores en modelos translucidos o de profundidad (fase E del plan).
