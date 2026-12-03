<p align="right">
  <a href="README.md"><img alt="Read in English" src="https://img.shields.io/badge/Read%20in-English-blue?style=for-the-badge"></a>
  <a href="https://github.com/ez2torta/cvs2-ps3"><img alt="GitHub" src="https://img.shields.io/badge/GitHub-ez2torta%2Fcvs2--ps3-181717?style=for-the-badge&logo=github"></a>
</p>

# CvS2 Naomi para PS3

**Capcom vs. SNK 2 Millionaire Fighting 2001** — la versión **arcade Naomi (Japón)** — corriendo **de forma nativa** en PlayStation 3 (con HEN/CFW), a la velocidad de la placa (59,79 fps). No es un emulador: el código del juego (la decompilación de [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc)) se compila a WebAssembly, de ahí a C (wasm2c) y a PowerPC (ppu-gcc), y el RSX dibuja los gráficos.

> Port por **Tortita / ONTortita** ([@ez2torta](https://github.com/ez2torta)). Inspiración: **Rukus** ([@Old_Man_Rukus](https://x.com/Old_Man_Rukus)). Código del juego: **gibletto/cvs2-naomi-dc** (AGPL-3.0). Capcom y SNK son dueños del juego.
>
> **No se incluye ningún dato del juego: necesitas tu propia copia de la imagen Naomi.**

## Qué trae

- 60 fps sostenidos en los stages probados (el más pesado, China, ronda 58-60), sonido en un hilo propio.
- **Menú de arranque** antes de cargar el juego: confirma la versión del ROM (cabecera Naomi / CAPCOM VS SNK 2 / JAPAN), muestra una captura del propio juego y deja elegir los controles.
- **Menú también dentro del juego**: mantén **SELECT** 1,5 s para abrirlo con el juego en pausa (perfiles y mandos se aplican al instante; lo que reconstruye imagen o sonido reinicia el juego). Incluye **Salir del juego**.
- **Controles independientes para 1P y 2P**: perfil, mando, sticks y atajos propios. Perfiles de fábrica y perfiles tuyos con nombre. Cada stick (izquierdo y derecho) se activa **por separado** (de fábrica solo el izquierdo) con zona muerta configurable (0-90 %). L1 y L2 son botones normales y se pueden asignar (incluso varios botones del tablero a un solo botón). **Sin turbo.**
- Atajos opcionales de depuración (captura L3+R3, registro detallado), apagados de fábrica.
- Pantalla: 4:3 original o estirada, 16:9 y 4:3 (CRT), marco lateral opcional (arte propio o tu `marco.png`), resolución interna 2x opcional.
- **Salida de video** (Opciones avanzadas): automática (la de la consola; una consola en 1080p usa 720p y su escalador hace el resto), 480p, 720p o 1080p. En 480p 4:3 la imagen llena la pantalla, sin bordes, como en una consola vieja; en 16:9 el juego va en una caja 4:3 con marco a los lados.
- Experimental: modelos 3D calculados en el RSX (Opciones avanzadas).

## Instalar (para jugar)

1. Una PS3 con HEN o CFW.
2. **Tu propia copia** de la imagen Naomi `SNKGD_SL.BIN` (*Capcom vs. SNK 2 Millionaire Fighting 2001*, GDL-0007A, Japón; 159.383.552 bytes). No se incluye ni se enlaza. Si no la tienes, [cómo sacarla del CHD](#de-dónde-sale-el-snkgd_slbin) (abajo).
3. Descarga `cvs2_arcade.pkg` de [Releases](../../releases) e instálalo desde el XMB (Juego → Instalar archivos de paquete).
4. Copia `SNKGD_SL.BIN` a `/dev_hdd0/tmp/`, a la carpeta del juego (`/dev_hdd0/game/CVS2NAT01/USRDIR/`) o a un USB (`/dev_usb000/SNKGD_SL.BIN`).
5. Abre **CvS2 Naomi Arcade JP**. Aparece el menú: X o START para jugar.

Las actualizaciones pequeñas (`patch.bin`) se copian por FTP a `USRDIR/`; el lanzador las aplica al abrir. Más detalle en `docs/PLAYING.md`.

## De dónde sale el SNKGD_SL.BIN

El juego necesita la imagen **descifrada** del disco Naomi. La versión que usamos es el disco **GDL-0007A**, el *Capcom vs. SNK 2 Millionaire Fighting 2001* japonés (set `cvs2mf` de MAME, Rev A). No es un `.bin` suelto de la red: se saca del CHD del set de MAME.

**Qué archivos hacen falta** (los dos de tu propia copia del set; no se incluyen ni se enlazan):

| Archivo | Tamaño (bytes) | SHA-1 | MD5 |
|---|---|---|---|
| `gdl-0007a.chd` (el disco, un GD-ROM) | 156.733.374 | `96b7719b463f27b4b4386c1c802127d77c006b35` | `e9e2895e76f03183fc49dfd0f3028b3d` |
| `317-5078-com.pic` (el PIC de la placa, trae la clave DES; está en el zip del set: `cvs2gd.zip`, `cvs2.zip` o `cvs2mf.zip`) | 16.384 | `0882d0e12ca4fb81dda2268cd12724a10278c220` | `34c1a307d3d0beec836d41d23f9d9ea2` |

El SHA-1 interno del CHD (el que muestra `chdman info`) es `2c7969edc7ce9af1101d4803b47b321dc05503e8`. El hash de un zip depende de cómo se empaquetó: comprueba el PIC de dentro.

**Cómo sacar el `.BIN`** (Python 3, `pip install pycryptodome`; lo hace `tools/make_image.py`, que usa las herramientas `cvs2rom.py` y `chd.py` de gibletto, no hace falta `chdman`):

```sh
scripts/setup_naomi.sh                      # una vez: baja el código de gibletto a build/gib/repo
mkdir rom && cp gdl-0007a.chd 317-5078-com.pic rom/    # el PIC suelto, o el zip del set
python3 tools/make_image.py rom SNKGD_SL.BIN
```

Lo que hace: lee el archivo `SNKGD_SL.BIN` de la pista de datos del CHD (GD-ROM, ISO9660), lo descifra con la clave del PIC (DES) y comprueba el resultado. Si todo va bien imprime:

```
SNKGD_SL.BIN: 159383552 bytes, SHA-1 27186663ebae9e8c7206327ba012296b63c29568
```

El resultado, y el archivo del que sale:

| `SNKGD_SL.BIN` | Tamaño (bytes) | SHA-1 | MD5 |
|---|---|---|---|
| **descifrado**: el que necesita la PS3 | 159.383.552 | `27186663ebae9e8c7206327ba012296b63c29568` | `8f9a62fa7e5b55156dbb8370100f8e47` |
| cifrado, tal como lo guarda el disco: **no funciona en la PS3** | 159.383.552 | `0c2b935ae3cfb6c85410a209fec4eab497066d84` | `3cee3da68fe3051563301d4f7a7f923a` |

SHA-256: descifrado `38fdb297f3c11a780d851c3a0b409cd57cc3f83c0a784deae1e4211e3a6feff5`, cifrado `2757a33025df13fc98a4e65abb74a4cb0f107287ce8c654d8bb83d2274a62123`. Los dos pesan lo mismo: solo el hash los distingue. `make_image.py` acepta cualquiera de los dos si lo dejas en `rom/` junto al PIC. Para comprobar cualquiera de estos archivos sin instalar nada: `python3 tools/check_rom.py <archivo>` (dice cuál tienes). Cópialo después a la PS3 como dice "Instalar" (FTP en modo **binario**; el nombre exacto `SNKGD_SL.BIN`).

(El CHD de la versión de Dreamcast, o el set americano `cvs2` / GDL-0008, no sirven para esta versión. El `SNKGD_SL.BIN` del GDL-0008 tiene el mismo tamaño y la misma cabecera: SHA-1 descifrado `1258fc29838da2b7d1202474df2e71be9615350f`, cifrado `ce1af4eaf9add2cacfc9a0c728263d9e9c12c631`.)

## ¿Por qué WebAssembly?

La respuesta corta, las opciones que se pesaron y lo que cuesta: [`docs/WHY-WASM.md`](docs/WHY-WASM.md) (en español e inglés).

## Contribuir

Issues y pull requests son bienvenidos; el proyecto se mantiene cuando hay tiempo. Ver [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Compilar

Todo se compila dentro de Docker; ver `docs/BUILD.md`. Resumen:

```sh
scripts/setup_naomi.sh                    # toolchain wasm y el codigo de gibletto + nuestros parches
scripts/dk sh /src/ps3/naomi/wcfg.sh      # compila el juego a wasm
scripts/dk sh /src/ps3/naomi/wlink.sh     # enlaza build/gib/cvs2.wasm
scripts/release.sh --pkg                  # app PS3 + build/release/cvs2_arcade.pkg
```

## Qué hay en el repositorio

| ruta | qué es |
|---|---|
| `ps3/wasm_port/` | **el port actual**: anfitrión del módulo wasm (`wasm_host.c`), arnés wasm2c (`harness.c`), app de PS3 (`app_ps3.c`), render RSX (`rdx.c`, `rd_rsx.c`, `shaders/`), controles y menú (`input.c`, `cfg.c`, `menu.c`, `ui.c`, `frame.c`) |
| `ps3/naomi/` | parche sobre el código de gibletto y los scripts del build wasm |
| `ps3/launcher/` | el lanzador (EBOOT) que aplica parches delta y arranca el juego, y el ícono |
| `scripts/` | `setup_naomi.sh`, `release.sh`, `dk` (contenedor), y scripts de las fases anteriores |
| `tests/`, `tools/` | pruebas en PC (controles, menú, marco), generadores (ícono, fuente), `make_image.py`, empaquetador de parches |
| `docs/` | planes y notas de medición (en español); empieza en `docs/INDEX.md` |
| `plat/`, `include/`, `ps3/frontend/`, `ps3/emit*`, `baseline/` | **historia**: el intento anterior (recompilación estática de la versión de PS2/PSP), que se abandonó por el port Naomi; se conserva como referencia |

## Licencia

AGPL-3.0 (ver `LICENSE`): el juego compilado es obra derivada del código de gibletto, que es AGPL-3.0, así que todo el repositorio y los paquetes publicados lo son. **El código fuente completo y correspondiente de cada release es este repositorio en su etiqueta, más `gibletto/cvs2-naomi-dc` en el commit indicado en `scripts/setup_naomi.sh`.** Terceros y atribuciones: `THIRD_PARTY.md`.

El repositorio no contiene ROMs, ni imágenes de disco, ni arte de Capcom/SNK. Úsalo solo con una copia que poseas legalmente.
