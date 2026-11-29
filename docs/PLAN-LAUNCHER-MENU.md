# Plan: menú de arranque con configuración de controles y créditos

Fecha: 2026-11-29. Estado: **solo plan, sin código**. Relacionado: `docs/PLAN-OPTIM-PPU.md`, `docs/PLAN-GPU-TL.md`.

## Qué se pide

1. Un menú al arrancar, **antes de que empiece a cargar el juego**, donde se puedan configurar los botones. L1 y L2 dejan de hacer lo
   que hacen hoy (ciclar el modo de depuración y el barrido de depuración) y pasan a ser botones normales: configurables como
   botón del tablero (uno o varios a la vez) o como atajo. **Sin turbo ni repetición automática** (decisión de la autora/autor del
   port). El objetivo es poder jugar con disposiciones totalmente inusuales.
2. El analógico izquierdo o el derecho (o los dos) puede mover la cruceta, con una zona muerta configurable en porcentaje.
3. Créditos: el nombre del autor de este port (**Tortita / ONTortita**, GitHub `ez2torta`), y el de las personas y repositorios que lo
   inspiraron: **Rukus** (https://x.com/Old_Man_Rukus) y el repositorio del código fuente de CvS2 para Dreamcast/Naomi
   (`gibletto/cvs2-naomi-dc`, AGPL).
4. **Selector independiente para el jugador 1 y el jugador 2** (lo más importante de todo el menú, ver la sección siguiente).
5. **Perfiles de controles**: unos de fábrica entre los que se elige, y perfiles propios con nombre que se escriben, se guardan y se
   reutilizan en otras ocasiones.
6. Una pantalla de bienvenida con una foto del juego que explique qué es esto: *Capcom vs. SNK 2 Millionaire Fighting 2001*, la
   versión **Naomi (arcade) japonesa**.

## Cómo está hoy

- `app_ps3.c: pad_bits()` traduce el mando a los bits JVS del tablero con una tabla fija: cuadrado B1, triángulo B2, R1 B3, cruz B4,
  círculo B5, R2 B6, start START, cruceta a las cuatro direcciones. SELECT mete moneda, L1 cicla `rdg_dbg`, L2 hace el barrido
  de depuración, L3+R3 pide una captura. Los sticks no se leen.
- Hay muchos archivos sueltos de configuración en USRDIR (`rate.txt`, `gputl.txt`, `novmx.txt`, `novsnd.txt`, `stage.txt`,
  `noauto.txt`...): no hay donde verlos ni cambiarlos sin FTP.
- `autoplay` está en 1: durante los primeros 3.000 frames la app pulsa botones sola para pasar la pantalla de monedas. Para un
  release debería ser una opción del menú (apagada por defecto).
- El launcher instalado (`ps3/launcher/launcher.c`, el EBOOT) solo aplica parches y lanza `game.self`. No tiene gráficos ni mando.

## Prioridad 1: el 1P y el 2P se configuran por separado

Cada jugador tiene **su propio selector, su propio perfil y sus propios sticks**; nada es compartido por defecto:

- La pantalla de bienvenida muestra **dos filas**: `1P  ◄ Arcade con stick ►` y `2P  ◄ Pad de pelea 6 botones ►`. Con izquierda y derecha se
  cambia el perfil de esa fila sin afectar a la otra. Editar, crear, renombrar, duplicar y borrar se hacen sobre el perfil de la fila
  elegida.
- Un perfil lleva todo lo de un jugador: vínculos de botones, atajos, y los sticks (como cruceta o no, cuál, zona muerta, 4 u 8 direcciones).
  Por eso 1P y 2P pueden tener disposiciones, sticks y zonas muertas totalmente distintos (dos personas con dos mandos distintos).
- `config.ini` guarda `p1.perfil=...` y `p2.perfil=...` por separado; los perfiles propios viven en una sola carpeta y cualquiera de los
  dos jugadores puede usar cualquiera. "Copiar el perfil del otro jugador" es un botón de comodidad, no una dependencia: después de
  copiar, cada uno queda independiente.
- Asignación del mando: cada jugador elige además qué mando físico usa (mando 1, mando 2, ... hasta lo que haya conectado), por si el
  que está en el puerto 0 no es el del jugador 1. Por defecto 1P = mando 1 y 2P = mando 2. Si falta un mando se avisa en su fila.
- Los atajos (moneda, captura, menú) se declaran por jugador: cada perfil tiene los suyos, y una moneda o una captura pedidas por el
  mando del 2P valen igual.
- Prueba en vivo en la misma pantalla: cada fila muestra qué botones y direcciones se activan en ese mando en ese momento.

## Decisión: dónde vive el menú

**En `game.self` (la app), al arrancar, justo después de `video_init` e `ioPadInit` y antes de cargar el módulo del juego.** Razones:

- Ya tiene RSX, mando, y el camino de pantalla (un cuadro de 640×480 sobre el display en 4:3).
- Se actualiza con los parches pequeños por FTP. Cambiar el EBOOT obliga a reinstalar el pkg (40 minutos por wifi).
- Para el usuario es "el launcher": aparece antes de que el juego cargue, y el EBOOT sigue siendo un actualizador invisible.

El menú sale **siempre** al arrancar, pero como confirmación: la primera pantalla muestra el perfil activo (el último que se eligió) y
"Jugar" ya seleccionado; X o START arranca de inmediato. Desde ahí se puede cambiar de perfil o editarlo. No hay saltar-menú ni
arranque automático (no se pidieron).

## Modelo de entrada

Capa nueva `input.c` (portable: se prueba en x86 con un mando simulado), que reemplaza `pad_bits`:

- **Entradas físicas (PI)**, por puerto: 16 botones (cruceta ×4, cruz, círculo, cuadrado, triángulo, L1, L2, L3, R1, R2, R3, START,
  SELECT) y 8 virtuales de los sticks (izq. arriba/abajo/izquierda/derecha y der. ×4). L2/R2 se pueden leer también como
  analógicos (`PRE_L2`, `PRE_R2`) con umbral.
- **Salidas**: bits JVS (`JVS_UP`... `JVS_B6`, `JVS_START`, `JVS_SERVICE`), moneda, y atajos (captura, menú, depuración...).
- **Vínculo** (`map[puerto][PI]`): una máscara JVS (puede juntar varios botones: un botón que da B1+B2 a la vez; es una pulsación
  conjunta, **no** una repetición) y un atajo opcional. Varias PI pueden dar el mismo botón y una PI puede dar varios. No hay turbo.
- **Sticks a cruceta**: por stick: apagado / como cruceta; zona muerta de 0 a 90 % (por defecto 40 %, centro en 128 de 0 a 255);
  ocho direcciones o cuatro; las direcciones del stick son PI virtuales, así que se pueden vincular a otra cosa (un stick como
  seis botones, por ejemplo). Direcciones opuestas a la vez dan ninguna, como `input_opposites` del tablero.
- **Atajos** (acciones que no son del tablero): abrir el menú durante el juego, captura de pantalla, ciclar el modo de depuración,
  barrido de depuración, moneda, pausa. Por defecto: moneda en SELECT, captura en L3+R3 (como hoy), menú en START+SELECT mantenidos un
  segundo, y **L1 y L2 libres** (sin vínculo por defecto; cada quien decide). Un atajo puede ser una combinación de hasta dos PI.

## Archivo de configuración

`USRDIR/config.ini`, texto editable por FTP, un valor por línea, con versión (`version=1`). Lectura tolerante: lo desconocido se
ignora, lo que falta toma el valor por defecto; si está dañado se renombra a `config.bad` y se usan los valores por defecto.
Copia también en `/dev_usb000/cvs2/` si hay un USB (opcional). Mantener SELECT+START al arrancar restaura los valores de fábrica.
Los archivos sueltos de hoy se leen una vez y se migran (o siguen valiendo como respaldo).

## Perfiles

- **De fábrica** (no se borran ni se editan; se copian para personalizar): *Arcade* (lo de hoy: cuadrado B1, triángulo B2, R1 B3, cruz B4,
  círculo B5, R2 B6, SELECT moneda; sticks apagados), *Arcade con stick* (igual y el stick izquierdo como cruceta, zona muerta 40 %),
  *Pad de pelea 6 botones* (L1 y R1 en la fila de arriba: B1 B2 B3 en cuadrado, triángulo, R1 y B4 B5 B6 en cruz, círculo, R2 con L1/L2 libres
  para los atajos). Las disposiciones exactas se afinan al implementarlas.
- **Propios**: "Personalizado" crea uno nuevo partiendo del perfil activo, con un **nombre escrito** con un teclado en pantalla (hasta 16
  caracteres: letras, números, espacio, guion; cruceta para mover, X escribe, círculo borra, START acepta). Se guarda en
  `USRDIR/perfiles/<nombre>.ini`. Se pueden renombrar, duplicar y borrar.
- `config.ini` guarda cuál es el perfil activo (el que aparece como confirmación al arrancar) y las opciones generales. Un perfil por
  jugador (puerto 0 y 1) o el mismo para los dos.

## Interfaz

- Todo se dibuja en un lienzo ARGB de 640×480 en la CPU (fuente de bits de 8×8 de dominio público ampliada ×2, con las letras
  acentuadas del español: ñ, á, é, í, ó, ú, ¡, ¿) y se muestra con el camino de pantalla existente (`rdg_show_image`: el cuadro sobre
  el display). Nada de texturas ni programas nuevos en el RSX.
- Navegación: cruceta o stick izquierdo, X/O aceptar y cancelar (como el juego), START arranca.
- **Pantalla de bienvenida**: una foto del juego a la izquierda y a la derecha qué es: "Capcom vs. SNK 2 Millionaire Fighting 2001,
  versión Naomi (arcade) japonesa, corriendo de forma nativa en PS3, no emulada", la **verificación del ROM** (ver más abajo), las dos filas
  de selector 1P y 2P, y "Jugar".
- Pantallas: **Jugar** · **Perfiles** (elegir, crear con nombre, renombrar, duplicar, borrar) · **Controles** (jugador 1, jugador 2) · **Sticks** (por stick: usar como cruceta, zona muerta con barra, prueba
  en vivo que muestra qué direcciones se activan) · **Opciones** (autoplay de arranque, velocidad 59,79/60, idioma, el modelo 3D en el
  RSX cuando esté listo, sonido en hilo propio, captura) · **Créditos** · **Restaurar valores**.
- Editar un vínculo: se elige el botón del tablero, "pulsa el botón del mando" (cuenta atrás de 5 s; reconoce botones y movimientos de
  los sticks pasados de la zona muerta; SELECT+START cancela). Una vista previa muestra el
  mando con lo que hace cada botón. Los conflictos (dos acciones en un botón) se avisan, no se prohíben.
- Idiomas: español e inglés (tabla de textos), por defecto el del sistema si se puede leer, si no español.

## Créditos (texto propuesto, por confirmar)

- Port a PlayStation 3: **Tortita / ONTortita** (GitHub `ez2torta`), repositorio `github.com/ez2torta/cvs2-ps3`.
- Código fuente del juego descompilado para Naomi/Dreamcast: `gibletto/cvs2-naomi-dc` (AGPL v3), con su versión 0.3.
- **Rukus** (https://x.com/Old_Man_Rukus): inspiración y el trabajo previo del que parte esto.
- Capcom y SNK por el juego; las herramientas usadas: PSL1GHT/ps3dev, wabt (wasm2c), zstd.
- Aviso de la AGPL: el programa es software libre; el código fuente completo, con estos cambios, está en el repositorio indicado.
  La pantalla de créditos muestra la dirección. (El ROM no se distribuye.)

## La foto del juego (y los derechos de autor)

Las dos imágenes que se propusieron son la pantalla de título del juego (una captura, de un anuncio de eBay) y la portada oficial
(arte de Capcom, de un sitio de música). Son material con derechos de terceros: **no se meten en el repositorio ni en el parche**,
que es público y AGPL. Alternativa que cumple lo pedido:

- La app guarda sola capturas de **su propio** juego, sacadas del ROM de quien lo usa, y el menú las muestra desde el arranque siguiente:
  la **pantalla de título** (el logotipo *Millionaire Fighting 2001* y el aviso de Capcom/SNK 2001) como `USRDIR/cover_title.ppm` y la
  **pantalla de Ratio Match** (la que distingue esta versión arcade) como `USRDIR/cover_ratio.ppm`. Se toman la primera vez que el juego
  llega a ellas (por número de frame en la demo, que es determinista, y por el flujo del autoplay inicial), sin que nadie tenga que hacer
  nada; y hay un atajo "guardar portada" para repetirla a mano. Sin ellas (primera vez) la bienvenida sale con el texto y un recuadro.
- Esto sirve para dejar claro **qué versión es**: título con *Millionaire Fighting 2001* y Ratio Match = la versión de arcade japonesa de Naomi.
- Quien quiera otra foto puede dejar un `cover.ppm` o `cover.png` propio en USRDIR (se carga si existe; el PNG con una decodificación
  pequeña de dominio público, tipo `stb_image`).
- Si se prefiere incluir una imagen en el repositorio, que sea una foto propia (hecha por la autora o el autor) o con permiso.

## Verificación de la versión (sin imágenes de nadie)

Además de la foto, el menú lee la cabecera del ROM (los primeros 0x200 bytes, instantáneo) y la muestra como prueba de qué se está cargando.
La cabecera del ROM de Naomi que tenemos dice `NAOMI · CAPCOM.,LTD. · CAPCOM VS SNK 2 · JAPAN`. Si coincide, el menú pone "Versión
verificada: Naomi, Capcom vs. SNK 2, Japón"; si no, avisa con el texto que traiga ("este ROM no es el que el port conoce") pero no
impide jugar. (Un CRC32 completo del ROM, 152 MB, tardaría varios segundos y se deja como acción opcional en Opciones.)

## El ícono del port

`ps3/launcher/assets/ICON0.PNG` (320×176) se rehízo con `tools/make_icon.py` (arte propio: sin logotipos de Capcom ni de SNK, solo el
nombre del juego en texto): rótulo "SEGA NAOMI", "CvS2" grande sobre el corte rojo y azul, "MILLIONAIRE FIGHTING 2001", y la franja
inferior "アーケード日本版 · JAPAN ARCADE" y "NATIVE ON PS3 · NOT EMULATED". Para la consola que ya lo tiene instalado se cambia por
FTP (`/dev_hdd0/game/CVS2NAT01/ICON0.PNG`, y el XMB lo toma al refrescar); en un pkg nuevo entra con `scripts/release.sh --pkg`. El
título del pkg (`PARAM.SFO`) cambia solo con un pkg nuevo.

## Fases

- **F0. Capa de entrada** (sin menú), con el estado **por jugador desde el principio** (perfil, sticks y mando asignado de cada uno): `input.c` con el modelo de arriba y valores por defecto iguales a los de hoy menos L1/L2/depuración
  (atajos sin vínculo, accesibles solo por configuración). Los sticks a cruceta con zona muerta. Prueba en x86 con un mando simulado
  (tabla de entradas → bits JVS) y comparación con `pad_bits` actual: mismos bits para los vínculos por defecto.
- **F1. Lienzo, fuente y menú base**: lienzo, texto, listas, barra, navegación; bienvenida con las dos filas de selector 1P/2P, la foto
  (`cover_title.ppm`, `cover_ratio.ppm` si existen, y su captura automática), la verificación del ROM, "Jugar" y "Créditos". Capturas del lienzo en PPM
  desde x86 para revisar el diseño sin consola. `rdg_show_image` en `rd_rsx.c`.
- **F2. Controles y sticks**: pantallas de vínculos con captura de botón, turbo, zona muerta con vista previa en vivo.
  Archivos `config.ini` y `perfiles/*.ini` (lectura/escritura y migración de los `.txt`), perfiles de fábrica, perfiles propios con
  el teclado en pantalla para el nombre.
- **F3. Opciones y limpieza**: autoplay apagado por defecto, idioma, resto de opciones, restaurar valores.
- **F4. Menú dentro del juego** (opcional): START+SELECT un segundo pausa, abre el mismo menú sobre el último cuadro y reanuda;
  el audio se silencia durante la pausa.

## Riesgos y cosas a decidir

- **Bloqueo por configuración mala** (todos los botones sin vínculo): siempre existe el atajo fijo SELECT+START mantenido (restaura) y el
  menú inicial navega con la cruceta y los sticks aunque el archivo diga lo contrario (la navegación del menú no usa los vínculos).
- **Latencia**: el vínculo se evalúa una vez por frame de juego, como hoy; turbo contado en frames del juego, no del reloj.
- **Mandos distintos del DualShock 3** (arcade sticks, mandos de baile): las PI son las que expone `ioPadGetData`; sin sticks, las
  PI virtuales quedan en cero.
- Segundo jugador: el puerto 1 tiene su propia tabla; por defecto igual a la del jugador 1.
- Resuelto: el nombre y los enlaces de los créditos, y que el menú sale siempre al arrancar (confirmando el perfil). Sin turbo.
- Preguntas abiertas: la foto (ver arriba: captura propia automática, o una foto con permiso); las disposiciones exactas de los perfiles
  de fábrica; soporte de teclado USB (no por ahora).

## Estado

- **F0 hecha (2026-11-29)**: `ps3/wasm_port/input.[ch]` (capa por jugador: perfil, sticks con zona muerta circular, 4 u 8 direcciones,
  combinaciones, atajos por evento) y `tests/input_test.c`. **Cada stick se activa por separado (`stick_on[2]`); de fábrica solo el izquierdo.**
  Perfiles de fábrica: *Arcade* (stick izq. activo, der. apagado), *Sin sticks*, *Hombros dobles* (L1=B3, L2=B6). L1 y L2 ya no son atajos de depuración.
- **F1-F3 hechas (2026-11-29, release 30, sin probar en consola)**:
  - `ui.[ch]` (lienzo 640x480 con texto Noto Sans OFL generado por `tools/make_font.py` → `font_data.h`), `cfg.[ch]` (`config.ini` y `perfiles.ini`,
    texto editable), `menu.[ch]` (pantallas), integrado en `app_ps3.c` justo después de iniciar video y mando, antes de instanciar el módulo.
    `nomenu.txt` en USRDIR lo omite (para pruebas por FTP).
  - Bienvenida con la foto (alterna `cover_warning.ppm` —la pantalla de aviso "solo para uso en Japón"— y `cover_ratio.ppm` —el Ratio Adjustment—),
    verificación de la cabecera del ROM, filas 1P y 2P con selector independiente (◄ ►), JUGAR, Opciones, Créditos.
  - Editor por jugador: perfil, stick izq./der. por separado (sí/no, zona muerta 0-90 % en pasos de 5, 4/8 direcciones), mando físico, botones y
    atajos (captura "pulsa el botón", quitar con Triángulo), Guardar, Guardar como… (teclado en pantalla), Borrar. Prueba en vivo con los círculos
    de los sticks y la zona muerta.
  - Opciones: pasar solas las pantallas iniciales (autoplay; sigue ENCENDIDO por defecto para no romper las pruebas), modelos 3D en el RSX, sonido en
    hilo propio, restaurar.
  - Las portadas las toma la app sola de la copia del usuario (frames 300 y 2250 del autoplay, si faltan), sin distribuir imágenes de nadie.
  - Prueba en PC: `tests/menu_shot.c` (mando simulado, capturas PPM del menú).
- **Depuración opcional (release 31)**: opción "Depuración (atajos y registro)", apagada por defecto (`depuracion=` en `config.ini`; `debug.txt` en USRDIR la fuerza). Apagada: L3+R3 (captura), modos y barrido no hacen nada (la moneda sigue en SELECT), y no hay registro periódico (ticks, fps, memoria, audio, ROM), ni hilo de latido, ni `trace.txt`, ni `shot.txt` remoto. Las líneas de arranque y los errores siguen en `cvs2_rsx.txt`.
- **Marco lateral opcional (release 32)**: Opciones → *Marco lateral*: Apagado (defecto) / Predeterminado (arte propio generado en `frame.c`, sin imágenes de Capcom/SNK) / Personalizado (`marco.png` en USRDIR, cualquier tamaño, PNG con transparencia sobre negro; si no se puede leer cae al predeterminado). `rd_rsx.c` dibuja un cuadrilátero a pantalla completa con la textura entre el limpiado y el cuadro 4:3 del juego (`rdg_set_frame`). Decodificador: `stb_image.h` (dominio público, solo PNG). Se aplica al arrancar el juego tras el menú (el menú aún no lo previsualiza). Prueba en PC: `tests/frame_shot.c`.
- **Release 33 (tras la primera prueba)**: (1) arreglo del dpad que no se mantenía: una lectura del mando sin datos nuevos (`len` 0) o fallida se tomaba como "soltó todo"; `pad_raw` ahora conserva el último estado (era el arreglo antiguo de `pad_bits`, que perdí al reescribirla). (2) Pantalla 4:3 / CRT: el aspecto sale del ajuste del sistema (`displayMode.aspect`); el cuadro del juego mide `dw * (4/3) / aspecto` píxeles de ancho (en 4:3 llena el ancho, en un modo 16:9 anamórfico 720x480 mide 540), así sale 4:3 en el cristal aunque los píxeles no sean cuadrados; sin barras no se dibuja el marco. (3) Opción *Imagen del juego*: 4:3 (original) o estirada a toda la pantalla.
- **Escalas gráficas (por hacer)**: `cvs2.cfg` de la versión SDL de gibletto trae `scale` (entero/ajustado/estirado), `pillars` (arte en los bordes), `resolution` (múltiplo entero de 640x480), `aa`, `sprites`, `hud`. Aquí ya están ajustado/estirado y el marco. La resolución interna es viable (el RT de 640x480 sería de 1280x960 con la misma geometría y un viewport al doble: bordes de modelos más lisos), pero cuesta 4x de relleno en la GPU y los sprites siguen siendo píxeles; se decide tras medir China (la lentitud ahí es de CPU).
- **Release 34**: Opciones se divide: *Opciones* (autoplay, marco, imagen del juego, restaurar) y *Opciones avanzadas...* (sonido en hilo, modelos 3D en el RSX, depuración).
- **Release 37**: menú nítido: el lienzo se dibuja al doble (1280x960, tipografía a 52/32 px) y se escala con filtro bilineal a la pantalla; el fondo es el arte del marco (o `marco.png`), oscurecido. Opción *Resolución del juego*: Original (1x) o 2x (superficie de 1280x960 con la misma geometría; la superficie se reduce al mostrarla; las portadas se promedian a 640x480). Por defecto 1x hasta medir la GPU.
- **Prueba 2026-11-29 (release 35)**: una ficha entera (~60.000 frames) con palanca arcade, sin cortes; fps 59-60, juego 5,5 ms en el stage más pesado visto. El dpad se quedaba pegado antes de la 33 porque el parche delta no se aplicaba (la consola seguía en la 32).
- Pendiente: probar en consola; menú dentro del juego (F4); idioma (por ahora solo español); mandos con mapeos distintos a DualShock.
