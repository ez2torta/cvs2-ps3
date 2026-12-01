# Instalar y jugar

## Instalar
1. PS3 con HEN o CFW. Instala `cvs2_arcade.pkg` (XMB → Juego → Instalar archivos de paquete). Aparece **CvS2 Naomi Arcade JP**.
2. Tu imagen `SNKGD_SL.BIN` (Naomi, *Capcom vs. SNK 2 Millionaire Fighting 2001*, Japón, 159.383.552 bytes) en `/dev_hdd0/tmp/`, `/dev_hdd0/game/CVS2NAT01/USRDIR/` o un USB (`/dev_usb000/`). Cómo sacarla del CHD (`gdl-0007a.chd`) y su SHA-1: README, «De dónde sale el SNKGD_SL.BIN».
3. Abre el juego. El primer arranque aplica el juego completo y tarda un poco más.

## El menú
Cruceta o stick izquierdo para moverte, X acepta, O vuelve, START juega.
- **JUGAR**: arranca con los perfiles elegidos.
- **1P / 2P**: ◄ ► cambia el perfil de ese jugador; X lo edita (perfil, stick izquierdo y derecho por separado, zona muerta, 4 u 8 direcciones, mando que usa, botones y atajos, guardar / guardar como / borrar). Cada jugador es independiente.
- **Opciones**: pasar solas las pantallas iniciales (apagado de fábrica), marco lateral, imagen 4:3 o estirada, resolución 2x, avanzadas (sonido en hilo, modelos 3D en el RSX, depuración), restaurar.
- **Créditos**.

Para reasignar un botón: elige la acción, pulsa X y luego el botón del mando (5 s). Triángulo quita la asignación. SELECT mete moneda (modo gratis). L3+R3 saca una captura solo con la depuración activada.

## Archivos (`USRDIR/`, por FTP)
| archivo | para qué |
|---|---|
| `config.ini`, `perfiles.ini` | lo que guarda el menú (texto, editable) |
| `marco.png` | tu marco lateral (Opciones → Marco lateral → Personalizado) |
| `nomenu.txt` | si existe, se salta el menú |
| `debug.txt` | si existe, activa la depuración (registro detallado en `cvs2_rsx.txt`) |
| `rate.txt` | velocidad del juego (50 a 70, o 0); por defecto 59,79 |
| `cover_warning.ppm`, `cover_ratio.ppm` | capturas de tu juego que usa el menú. Se crean una sola vez al activar Opciones → «Pasar solas las pantallas iniciales» y pulsar JUGAR (el juego pulsa START solo y se congela unos segundos al capturar); apágala después. Puedes borrarlos para rehacerlos |
| `pausa.png` | imagen fija que se ve detrás del XMB al pulsar PS en el menú (16:9; si no existe, usa el arte del marco) |
| `xmb.txt` | milisegundos entre cuadros mientras el XMB está abierto (por defecto 15) |
| `patch.bin` | actualización: se aplica al abrir y se borra |
| `launcher.txt`, `cvs2_rsx.txt` | registros del lanzador y de la app |

Si tras subir un `patch.bin` el juego no cambia, mira `launcher.txt`: un parche delta solo se aplica sobre la build exacta para la que se hizo (`base mismatch`); el `game_full.bin` de la release se aplica sobre cualquiera.
