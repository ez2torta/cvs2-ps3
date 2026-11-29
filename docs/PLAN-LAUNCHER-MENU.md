# Plan: menú de arranque con configuración de controles y créditos

Fecha: 2026-11-29. Estado: **solo plan, sin código**. Relacionado: `docs/PLAN-OPTIM-PPU.md`, `docs/PLAN-GPU-TL.md`.

## Qué se pide

1. Un menú al arrancar, **antes de que empiece a cargar el juego**, donde se puedan configurar los botones. L1 y L2 dejan de hacer lo
   que hacen hoy (ciclar el modo de depuración y el barrido de depuración) y pasan a ser botones normales: configurables como
   botón del tablero, como botón repetido (turbo) o como atajo. El objetivo es poder jugar con disposiciones totalmente inusuales.
2. El analógico izquierdo o el derecho (o los dos) puede mover la cruceta, con una zona muerta configurable en porcentaje.
3. Créditos: el nombre del autor de este port, y el de las personas y repositorios que lo inspiraron: **Rukus** y el repositorio del
   código fuente de CvS2 para Dreamcast/Naomi (`gibletto/cvs2-naomi-dc`, AGPL).

## Cómo está hoy

- `app_ps3.c: pad_bits()` traduce el mando a los bits JVS del tablero con una tabla fija: cuadrado B1, triángulo B2, R1 B3, cruz B4,
  círculo B5, R2 B6, start START, cruceta a las cuatro direcciones. SELECT mete moneda, L1 cicla `rdg_dbg`, L2 hace el barrido
  de depuración, L3+R3 pide una captura. Los sticks no se leen.
- Hay muchos archivos sueltos de configuración en USRDIR (`rate.txt`, `gputl.txt`, `novmx.txt`, `novsnd.txt`, `stage.txt`,
  `noauto.txt`...): no hay donde verlos ni cambiarlos sin FTP.
- `autoplay` está en 1: durante los primeros 3.000 frames la app pulsa botones sola para pasar la pantalla de monedas. Para un
  release debería ser una opción del menú (apagada por defecto).
- El launcher instalado (`ps3/launcher/launcher.c`, el EBOOT) solo aplica parches y lanza `game.self`. No tiene gráficos ni mando.

## Decisión: dónde vive el menú

**En `game.self` (la app), al arrancar, justo después de `video_init` e `ioPadInit` y antes de cargar el módulo del juego.** Razones:

- Ya tiene RSX, mando, y el camino de pantalla (un cuadro de 640×480 sobre el display en 4:3).
- Se actualiza con los parches pequeños por FTP. Cambiar el EBOOT obliga a reinstalar el pkg (40 minutos por wifi).
- Para el usuario es "el launcher": aparece antes de que el juego cargue, y el EBOOT sigue siendo un actualizador invisible.

El menú se muestra siempre al arrancar con "Jugar" seleccionado (X o START arranca en un segundo). Opciones: arranque automático tras N
segundos (apagado por defecto) y "saltar el menú" (mantener SELECT en el arranque lo abre aunque esté en saltar).

## Modelo de entrada

Capa nueva `input.c` (portable: se prueba en x86 con un mando simulado), que reemplaza `pad_bits`:

- **Entradas físicas (PI)**, por puerto: 16 botones (cruceta ×4, cruz, círculo, cuadrado, triángulo, L1, L2, L3, R1, R2, R3, START,
  SELECT) y 8 virtuales de los sticks (izq. arriba/abajo/izquierda/derecha y der. ×4). L2/R2 se pueden leer también como
  analógicos (`PRE_L2`, `PRE_R2`) con umbral.
- **Salidas**: bits JVS (`JVS_UP`... `JVS_B6`, `JVS_START`, `JVS_SERVICE`), moneda, y atajos (captura, menú, depuración...).
- **Vínculo** (`map[puerto][PI]`): una máscara JVS (puede juntar varios botones: un botón que da B1+B2 a la vez), un modo turbo
  (apagado, o N Hz: se pulsa y se suelta cada frame contado a 59,79 por segundo) y un atajo opcional. Varias PI pueden dar el mismo
  botón y una PI puede dar varios.
- **Sticks a cruceta**: por stick: apagado / como cruceta; zona muerta de 0 a 90 % (por defecto 40 %, centro en 128 de 0 a 255);
  ocho direcciones o cuatro; las direcciones del stick son PI virtuales, así que se pueden vincular a otra cosa (un stick como
  seis botones, por ejemplo). Direcciones opuestas a la vez dan ninguna, como `input_opposites` del tablero.
- **Atajos** (acciones que no son del tablero): abrir el menú durante el juego, captura de pantalla, ciclar el modo de depuración,
  barrido de depuración, moneda, pausa. Por defecto: moneda en SELECT, captura en L3+R3 (como hoy), menú en START+SELECT mantenidos un
  segundo, y **L1 y L2 libres** (L1 → B3 repetido? no: sin vínculo por defecto; el usuario decide). Un atajo puede ser una
  combinación de hasta dos PI.

## Archivo de configuración

`USRDIR/config.ini`, texto editable por FTP, un valor por línea, con versión (`version=1`). Lectura tolerante: lo desconocido se
ignora, lo que falta toma el valor por defecto; si está dañado se renombra a `config.bad` y se usan los valores por defecto.
Copia también en `/dev_usb000/cvs2/` si hay un USB (opcional). Mantener SELECT+START al arrancar restaura los valores de fábrica.
Los archivos sueltos de hoy se leen una vez y se migran (o siguen valiendo como respaldo).

## Interfaz

- Todo se dibuja en un lienzo ARGB de 640×480 en la CPU (fuente de bits de 8×8 de dominio público ampliada ×2, con las letras
  acentuadas del español: ñ, á, é, í, ó, ú, ¡, ¿) y se muestra con el camino de pantalla existente (`rdg_show_image`: el cuadro sobre
  el display). Nada de texturas ni programas nuevos en el RSX.
- Navegación: cruceta o stick izquierdo, X/O aceptar y cancelar (como el juego), START arranca.
- Pantallas: **Jugar** · **Controles** (jugador 1, jugador 2) · **Sticks** (por stick: usar como cruceta, zona muerta con barra, prueba
  en vivo que muestra qué direcciones se activan) · **Opciones** (autoplay de arranque, velocidad 59,79/60, idioma, el modelo 3D en el
  RSX cuando esté listo, sonido en hilo propio, captura) · **Créditos** · **Restaurar valores**.
- Editar un vínculo: se elige el botón del tablero, "pulsa el botón del mando" (cuenta atrás de 5 s; reconoce botones y movimientos de
  los sticks pasados de la zona muerta; SELECT+START cancela), y luego se elige turbo y su frecuencia. Una vista previa muestra el
  mando con lo que hace cada botón. Los conflictos (dos acciones en un botón) se avisan, no se prohíben.
- Idiomas: español e inglés (tabla de textos), por defecto el del sistema si se puede leer, si no español.

## Créditos (texto propuesto, por confirmar)

- Port a PlayStation 3: el nombre que indique la autora o autor del port (**pendiente de que lo diga**), repositorio
  `github.com/ez2torta/cvs2-ps3`.
- Código fuente del juego descompilado para Naomi/Dreamcast: `gibletto/cvs2-naomi-dc` (AGPL v3), con su versión 0.3.
- **Rukus**: inspiración y el trabajo previo del que parte esto (pendiente de que se diga qué enlace o nota va con su nombre).
- Capcom y SNK por el juego; las herramientas usadas: PSL1GHT/ps3dev, wabt (wasm2c), zstd.
- Aviso de la AGPL: el programa es software libre; el código fuente completo, con estos cambios, está en el repositorio indicado.
  La pantalla de créditos muestra la dirección. (El ROM no se distribuye.)

## Fases

- **F0. Capa de entrada** (sin menú): `input.c` con el modelo de arriba y valores por defecto iguales a los de hoy menos L1/L2/depuración
  (atajos sin vínculo, accesibles solo por configuración). Los sticks a cruceta con zona muerta. Prueba en x86 con un mando simulado
  (tabla de entradas → bits JVS) y comparación con `pad_bits` actual: mismos bits para los vínculos por defecto.
- **F1. Lienzo, fuente y menú base**: lienzo, texto, listas, barra, navegación; "Jugar" y "Créditos". Capturas del lienzo en PPM
  desde x86 para revisar el diseño sin consola. `rdg_show_image` en `rd_rsx.c`.
- **F2. Controles y sticks**: pantallas de vínculos con captura de botón, turbo, zona muerta con vista previa en vivo.
  Archivo `config.ini` (lectura/escritura y migración de los `.txt`).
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
- Preguntas abiertas: el nombre y los enlaces de los créditos; si el menú sale siempre o solo con un botón mantenido; si hace falta
  soporte de teclado (no por ahora).
