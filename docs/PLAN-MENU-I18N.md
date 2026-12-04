# Plan: menú nuevo, más rápido y con i18n

Fecha: 2026-12-03. Estado: **solo plan, sin código**. Relacionado: **`docs/ESTUDIO-USABILIDAD-MENU.md`** (el estudio de
usabilidad que manda sobre la estructura), `docs/PLAN-LAUNCHER-MENU.md` (el menú actual), `docs/PLAN-GPU-TL.md` y
`docs/PLAN-OPTIM-PPU.md` (el RSX y la PPU).

## 0. Decisiones (2026-12-03)

| Tema | Decisión |
|---|---|
| Idiomas | **Español, inglés y portugués**. Nada de japonés por ahora (la fuente sigue siendo solo latina). |
| Estilo visual | Libre: lo importante es que sea claro y rápido. |
| Retratos y escenarios | **Del juego**, capturados en la consola del usuario desde su propia copia (nunca en el repo). |
| Resolución del diseño | **720p** (1280×720 lógico), pero tiene que verse bien en **1080p, 720p, 480p 16:9, 480p 4:3 y 480i**. Ver la sección 5b. |
| Orden | **Primero la usabilidad** (la estructura de los menús, según el estudio), después el dibujo. La respuesta rápida y el bajo consumo de CPU sí van desde el principio. |

## 1. La respuesta corta

**El menú no va lento porque el juego corra por debajo.** El juego **no corre** mientras el menú está abierto:

- El menú de arranque (`menu_run` en `app_ps3.c`) se abre **antes** de instanciar el módulo del juego.
- El menú dentro del juego (SELECT sostenido) llama a `menu_run` **desde el bucle principal**: el juego queda congelado
  hasta que el menú termina. Solo sigue vivo el hilo de audio.

**La lentitud es el dibujo por software en la PPU.** Cada vuelta del bucle del menú:

1. vuelve a dibujar **todo** el lienzo de 1280×960 en la CPU, aunque nada haya cambiado (fondo, paneles con transparencia,
   texto, la portada reducida píxel a píxel);
2. compara el lienzo entero (4,9 MB) con el anterior;
3. si cambió, lo **escala en la CPU** (bilineal) al tamaño de la pantalla (hasta 1440×1080);
4. espera el flip y además hace **siempre** un `usleep(15000)`.

Y la repetición de teclas cuenta **vueltas del bucle**, no tiempo. Con el bucle lento, mantener una dirección tarda mucho en
empezar a repetir (14 vueltas) y luego repite despacio. Por eso se siente "poco responsivo" y no solo "lento".

### Lo medido (x86, 2026-12-03, `build/mbench/bench.c`, no versionado)

El código del menú es portable, así que se compiló tal cual en x86 (Docker, `gcc -O2`) con un host falso:

| Pieza (por cuadro) | x86 |
|---|---|
| `draw_main` completo (pantalla principal) | **9,4 ms** |
| …de eso, la portada (`ui_image`, reducir 640×480 a 296×222 promediando) | **6,2 ms** |
| …el fondo (`memcpy` 1280×960) | 0,5 ms |
| …7 filas con transparencia (`row`) | 1,0 ms |
| …12 líneas de texto | 0,5 ms |
| `draw_list` (pantalla de Opciones) | 3,6 ms |
| comparar el lienzo (`memcmp`) | 0,4 ms |
| escalar a 1280×720 | 3,8 ms |
| escalar a 1440×1080 (4:3 en 1080p) | 6,2 ms |

En x86, la pantalla principal cuesta ~16 ms de CPU por cuadro, **más los 15 ms del `usleep` y la espera del flip**. La PPU del
Cell es mucho más lenta en este tipo de código (escalar, en orden, mucho tráfico de memoria). **No está medido en la consola**:
si fuera 5-10 veces más lenta, el menú iría a unos 5-10 cuadros por segundo, que encaja con lo que se nota. La fase 0 lo mide.

## 2. Objetivos

1. **Responsivo**: la entrada se lee a 60 Hz siempre, la repetición de teclas va por tiempo, y el cursor se mueve en el mismo
   cuadro en que se pulsa. Meta: el menú a 60 fps en 720p y 1080p.
2. **i18n**: todo el texto visible en tablas de cadenas, en **español, inglés y portugués**. El idioma sale del de la
   consola y se puede cambiar en Opciones.
3. **Más visual**: imágenes y no solo listas: tarjetas grandes en la pantalla principal, iconos de los botones del mando
   (✕ ○ □ △ en vez de "X / O"), un dibujo del mando con lo que hace cada botón, retratos y escenarios en el entrenamiento.
4. **Más fácil de usar**: la estructura del estudio de usabilidad (entrenamiento a 3 pulsaciones, menú del juego distinto
   en arcade y en entrenamiento, ○ siempre atrás, confirmar lo destructivo, avisar lo que reinicia).
5. **Mantener todo lo que hay**: ninguna función se pierde y el `config.ini` y `perfiles.ini` actuales siguen valiendo
   (la sección 7 lo lista).
6. **Seguir siendo portable y probable en x86**: el menú se prueba en el PC y saca capturas de cada pantalla en cada idioma
   sin tocar la consola.

## 3. Tres caminos para el dibujo

| | A. Arreglos rápidos (CPU) | B. Componer en el RSX | C. Interfaz entera en el RSX |
|---|---|---|---|
| Idea | El mismo dibujo por software, pero solo cuando algo cambia y sin trabajo repetido | La CPU dibuja capas a 640×480; el RSX las escala y las mezcla | Texto, paneles e imágenes son quads y texturas del RSX; la CPU solo decide qué dibujar |
| Ganancia esperada | De 5-10 fps a cerca de 60 en navegación normal | 60 fps estables, animaciones baratas | 60 fps con margen, animaciones libres |
| Trabajo | 1-2 días | 3-5 días | 1-2 semanas |
| Riesgo | Bajo | Medio: compartir el estado del RSX con el renderer del juego | Medio-alto: atlas de fuentes, lotes de quads |
| Se reutiliza | Todo | `rdg_set_overlay` ya sube texturas ARGB parciales (solo las filas que cambian) | Lo del camino B, más el atlas |

**Recomendación: A primero, después B. C solo si B no alcanza.** A arregla casi toda la sensación de lentitud con muy poco
riesgo, y B deja la base para animaciones e imágenes grandes sin coste de CPU.

### A. Arreglos rápidos (detalle)

1. **La portada se reduce una sola vez** al cargarla (hoy, 6,2 ms de los 9,4 de cada cuadro), y se cachean igual el fondo
   oscurecido con la cabecera y el pie ya pintados.
2. **Dibujar solo cuando algo cambia**: un contador de cambios (`M.dirty`) que se marca al mover el cursor, cambiar un valor,
   el parpadeo del cursor de texto o la prueba en vivo de los sticks. Sin cambios, ni se dibuja ni se compara nada. Se elimina
   el `memcmp` de 4,9 MB.
3. **Rectángulos sucios**: cuando solo cambia el cursor, se redibujan las dos filas afectadas y se escala solo esa franja.
4. **Leer la entrada por tiempo**: la repetición de teclas se mide en milisegundos (p. ej. 250 ms y luego cada 60 ms), no en
   vueltas del bucle. Se quita el `usleep(15000)` fijo: el ritmo lo marca la espera del flip.
5. **Mezcla más barata**: la transparencia de `ui_rect` divide por 255 tres veces por píxel; con `>> 8` y las dos mitades del
   color a la vez (como `lerp8` en `app_ps3.c`) cuesta una fracción.
6. **El escalado a pantalla, solo de lo que cambió** (va con el punto 3). Si sigue pesando, que lo haga el RSX: eso ya es el
   camino B.

### B. Componer en el RSX (detalle)

- El lienzo pasa a ser **capas** de 640×480 (o 1280×720 si se quiere más nitidez): fondo (estático), contenido (la pantalla)
  y superposición (diálogos, como "pulsa el botón"). Cada una es una textura en la memoria de video.
- La CPU solo dibuja y sube **la capa y las filas que cambiaron** (lo mismo que ya hace `rdg_set_overlay` para el
  entrenamiento). El RSX escala con filtrado bilineal y mezcla las capas: gratis para la CPU.
- **Animaciones baratas**: cursor que se desliza, fundidos entre pantallas, brillo pulsante en el elemento elegido; solo cambian
  la posición o la opacidad de un quad.
- **El menú dentro del juego encima del juego congelado**: el último cuadro del juego queda de fondo, oscurecido, y el menú
  aparece por encima en vez de reemplazar la pantalla. Se siente como una pausa de verdad.
- Las imágenes grandes (portadas, dibujo del mando, escenarios) son texturas propias que se suben **una vez**.

### C. Interfaz entera en el RSX (solo si hace falta)

Atlas de la fuente (las dos tallas de Noto Sans ya están rasterizadas en `font_data.h`) como textura; cada glifo, panel e imagen
es un quad. La CPU ya no pinta píxeles. Es lo más fluido, pero es casi un motor de interfaz nuevo.

## 4. Arquitectura nueva del menú

Hoy `menu.c` (675 líneas) mezcla datos, lógica y dibujo: cada pantalla tiene su `draw_*` y su `update_*` con `switch` por índice,
y las cadenas están metidas en el código. Propuesta:

```
ps3/wasm_port/
  menu/
    menu_model.c   pantallas declarativas: lista de elementos con tipo, clave de texto, valor y acción
    menu_view.c    widgets genéricos: lista, fila con valor, interruptor, deslizador, tarjeta, teclado, diálogo
    menu_input.c   navegación por tiempo (repetición en ms), mandos 0..6, captura de botón
    i18n.c / i18n.h  t(STR_ID) -> cadena del idioma activo
    i18n/es.txt, en.txt ...  las cadenas (fuente de verdad)
  ui.c             primitivas de dibujo (se queda; se optimiza en la fase 1)
```

**Pantallas declarativas.** Cada elemento es un dato y no una rama de `switch`:

```c
static const MENU_ITEM opt_items[] = {
    { IT_TOGGLE, S_OPT_AUTOPLAY, S_HELP_AUTOPLAY, .val = &cfg.autoplay },
    { IT_ENUM,   S_OPT_FRAME,    S_HELP_FRAME,    .val = &cfg.frame, .opts = { S_OFF, S_FRAME_DEFAULT, S_FRAME_CUSTOM } },
    { IT_SUBMENU,S_OPT_ADVANCED, S_HELP_ADVANCED, .next = SCR_ADV },
    ...
};
```

Un solo código dibuja y mueve todas las listas. Agregar una opción es agregar una línea. La ayuda de cada elemento sale en un
panel lateral para el elemento elegido, en vez de los 4-5 renglones fijos que hay hoy debajo de cada lista.

**El host no cambia de forma** (`MENU_HOST`: mandos, presentar, salir). Se le agrega `present_layers()` para el camino B, y en
x86 un host que guarda PNG.

## 5. i18n

### Las cadenas

- **Fuente de verdad**: un archivo por idioma, `ps3/wasm_port/i18n/es.txt`, `en.txt`, en formato `CLAVE = texto` (UTF-8),
  fácil de editar y de pasar a quien traduzca.
- `tools/make_i18n.py` genera `i18n_data.h`: un `enum` de claves y una tabla por idioma. Comprueba que **todas las claves existan
  en todos los idiomas** (si falta una, usa el inglés y avisa en el build) y que los `%d` / `%s` coincidan.
- **Comprobación de ancho**: el diseño es de posiciones fijas, así que el script mide cada cadena con las métricas de la fuente
  (las mismas de `font_data.h`) y avisa si no cabe en su caja. El inglés suele ser más corto que el español; el alemán o el
  francés, más largos.
- Hay ~290 cadenas visibles en `menu.c`, más la pantalla de carga del entrenamiento (`app_ps3.c`) y las etiquetas de la lectura
  del entrenamiento (`train_view.h`). **El registro (`cvs2_rsx.txt`) no se traduce**: es para depurar.

### El idioma

- Al arrancar: `sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_LANG)` (está en PSL1GHT). Español → `es`, inglés US/GB → `en`,
  portugués (Portugal y Brasil) → `pt`, el resto → `en`.
- Opciones → **Idioma**: Automático (el de la consola) / Español / English / Português. Se guarda en `config.ini` como `idioma=auto`.
  Una clave nueva; las viejas no cambian.

### La fuente

- `tools/make_font.py` (Noto Sans Bold) hoy rasteriza un juego fijo de caracteres latinos. Pasa a sacar el juego de caracteres
  **de las cadenas de todos los idiomas**: solo entra lo que se usa.
- Español, inglés y portugués son latinos: el portugués solo agrega unas pocas letras (ã õ ç â ê ô à). La búsqueda lineal
  de glifos (`find` en `ui.c`) pasa a una tabla directa por código.
- El japonés queda fuera por decisión; si algún día se quiere, `FGLYPH.code` ya es de 16 bits.

### Nombres del juego

Personajes y grooves se quedan como están (son nombres propios). Los nombres de los escenarios ("Japón: festival de linternas")
sí se traducen. Las teclas del mando pasan a **iconos** (✕ ○ □ △ L1 R1 START SELECT) dibujados como imágenes: no dependen del
idioma y se entienden de un vistazo.

## 5b. Resoluciones: un diseño de 720p que se vea bien en todas

**Cómo es hoy:** el lienzo lógico es 640×480 (4:3) dibujado al doble (1280×960) y escalado a la pantalla en una caja 4:3. La
app ya sabe la salida (`videoGetState`: 480, 720 o 1080) y la forma de la pantalla (`disp_aspect`: 4:3 o 16:9).

**Propuesta:**

| Salida | Lienzo lógico | Escala del RSX | Qué se ve |
|---|---|---|---|
| 1080p 16:9 | 1280×720 | ×1,5 | todo, con panel lateral de ayuda e imágenes |
| 720p 16:9 | 1280×720 | ×1 | todo |
| 480p 16:9 (720×480 anamórfico) | 1280×720 | ×0,5625 horizontal, ×0,667 vertical | todo; el RSX deshace la deformación |
| 480p 4:3 / 480i 4:3 | **960×720** | ×0,667 | la columna central; la ayuda pasa a una línea abajo |

- **Altura fija de 720 y ancho según la forma de la pantalla.** Todo lo esencial vive en una **columna central de 960 px**;
  lo que está a los lados en 16:9 (panel de ayuda, retratos grandes, arte) se recoloca o se oculta en 4:3. La disposición
  usa anclas (centro, izquierda, derecha), no coordenadas fijas.
- **Zona segura de televisor**: los televisores de tubo y muchos LCD en 480i/480p recortan los bordes. El contenido
  importante queda dentro del 90 % central (márgenes de 64×36 px en el lienzo de 720).
- **480i (entrelazado)**: las líneas horizontales de 1 píxel parpadean. Bordes y separadores de **al menos 3 px** en el
  lienzo de 720 (2 px reales en 480), nada de detalles finos que vibren, y texto que en 480 líneas siga siendo legible.
- **Tamaños de texto**: hoy la letra pequeña mide unos 24 px de alto en 480 líneas (ascendente de la fuente pequeña), que
  es generoso. El diseño nuevo puede bajarla un poco para que quepa más, pero **no menos de ~28 px en el lienzo de 720
  (≈19 px reales en 480)**. El script de i18n avisa si un texto no cabe en el ancho de **4:3**, que es el más estrecho.
- **La fuente**, rasterizada para el lienzo de 720 y otra vez a ×1,5 para 1080p (se elige según la salida), para que el
  texto no se vea borroso al escalar.
- **Prueba**: el host x86 saca capturas de cada pantalla a 1280×720 **y** a 960×720, y simula la reducción a 720×480 para
  revisar 480p de un vistazo. En la consola hay que probar al menos 1080p, 480p 4:3 y 480i (con un televisor o capturadora).

## 6. Más visual: propuesta de pantallas

La estructura (qué hay en cada pantalla y en qué orden) la manda `docs/ESTUDIO-USABILIDAD-MENU.md`, sección 4. Esta tabla
es solo la parte visual.

| Pantalla | Hoy | Propuesta |
|---|---|---|
| Principal | Portada a la izquierda, lista a la derecha | Portada grande de fondo (difuminada) y **tarjetas** grandes: JUGAR, ENTRENAMIENTO, CONTROLES, OPCIONES. Estado del ROM y de los mandos como insignias pequeñas |
| Controles 1P/2P | Lista de 13 filas + prueba de sticks | **Dibujo del mando** con una etiqueta en cada botón ("B1", "B2", "Moneda"...); se elige el botón en el dibujo. La prueba en vivo ilumina el botón pulsado |
| Botones y atajos | Lista de 15 salidas | Integrado en el dibujo del mando; la lista queda como vista alternativa |
| Entrenamiento | 3 pantallas; texto: "Kyo", "K (SNK)", "1"; △ para cambiar de columna | **Una pantalla** con el cursor en EMPEZAR; **cuadrícula de retratos** del juego para elegir personaje; miniatura del escenario; grooves como insignias de color |
| Opciones | Lista larga con ayuda fija abajo | Lista con **panel de ayuda** del elemento elegido y, donde sirva, vista previa (marco lateral, 4:3 / estirado) |
| Menú dentro del juego | Reemplaza la pantalla; el mismo árbol en arcade y en entrenamiento | **Encima del juego congelado** (oscurecido) y **distinto según el modo**: en entrenamiento, los ajustes de la pelea en la primera pantalla |

**Cuidado con las imágenes del juego.** El repo **no puede incluir arte de Capcom/SNK** (el README y `.gitignore` ya lo evitan).
Dos fuentes legítimas:
1. **Arte propio**: iconos, el dibujo del mando, fondos. Se dibujan desde cero y van en el repo.
2. **Lo que sale de la copia del usuario en tiempo de ejecución**, como ya se hace con `cover_warning.ppm` y `cover_ratio.ppm`:
   capturas del juego que corre en su consola. Los retratos y las miniaturas de escenarios se pueden capturar igual: una vez,
   con el mismo mecanismo de arranque automático del entrenamiento, y guardar en `USRDIR/`. Si no existen todavía, se usa un
   marcador con el nombre.

## 7. Lo que se mantiene (lista de comprobación)

- Comprobación del ROM (cabecera + tamaño), con su mensaje.
- 1P y 2P independientes: perfil, mando (0-6), cada stick por separado, zona muerta 0-90 %, 4/8 direcciones.
- Perfiles de fábrica y propios: guardar, guardar como (teclado en pantalla), borrar con confirmación; marca de "sin guardar".
- Asignar botones y atajos (captura con 5 s de espera, Triángulo quita), varias salidas por botón, combinaciones de atajos.
- Prueba en vivo de los sticks y de lo que recibe el tablero.
- Opciones: pasar solas las pantallas iniciales, marco lateral (apagado / propio / `marco.png`), 4:3 o estirada, resolución 2x,
  restaurar valores de fábrica, créditos.
- Avanzadas: salida de video, sonido en hilo, modelos 3D en la GPU, depuración.
- Entrenamiento: sesión 1v1 (personaje, groove y ratio de cada jugador, escenario), lectura, medidor, cajas, tabla, dummy,
  vida, super, reloj, volver al modo normal.
- Menú dentro del juego con SELECT 1,5 s, "Salir del juego", y que lo que se pueda aplicar sin reiniciar se aplique al momento.
- XMB (botón PS): la imagen fija `pausa.png` y `xmb.txt`.
- Archivos de USRDIR (`nomenu.txt`, `debug.txt`...) y **las claves de `config.ini` y `perfiles.ini`**: una instalación vieja
  sigue funcionando sin perder nada.
- Créditos tal cual (Tortita / ONTortita, Rukus, gibletto/cvs2-naomi-dc, AGPL).

## 8. Fases

| Fase | Qué | Aceptación | Estimación |
|---|---|---|---|
| **0. Medir en la PS3** | Tiempos por cuadro en el registro: dibujo, comparación, escalado, flip, y fps del menú, en 1080p, 720p y 480p | Una línea `menu: N fps, dibujo X ms, escalado Y ms` cada segundo, con números reales de la consola | 1 build y 10 min de consola |
| **1. Respuesta rápida y poca CPU (A)** | Portada y fondo cacheados, dibujo solo con cambios, entrada por tiempo, sin `usleep` fijo, mezcla barata, escalado de la franja que cambia. Se arreglan de paso los textos que se salen (E4, G5) | El menú a ≥ 50 fps navegando; mantener ↓ repite a ritmo constante; CPU casi cero con el menú quieto; ningún texto cortado | 1-2 días |
| **2. Usabilidad: la estructura nueva** | Lo del estudio, sección 4: pantalla de entrenamiento única con el cursor en EMPEZAR, menú del juego según el modo, ○ siempre atrás, teclado cancelable, confirmaciones, aviso de reinicio (↻), un solo nombre por cosa, ayuda del elemento elegido. Con el modelo declarativo (`menu_model` / `menu_view` / `menu_input`) | Las tareas T1-T10 con las pulsaciones de la tabla del estudio; todo lo de la sección 7 sigue; `config.ini` viejo carga igual | 3-4 días |
| **3. i18n (es, en, pt)** | Tablas de cadenas, `make_i18n.py` con comprobación de ancho, idioma de la consola y opción Idioma, fuente con las letras del portugués | Capturas x86 de cada pantalla en los 3 idiomas, sin avisos de ancho | 2 días + revisión de las traducciones |
| **4. Diseño de 720p y RSX (B)** | Lienzo 1280×720 / 960×720 con anclas, capas como texturas, escalado y mezcla en el RSX, menú del juego sobre el juego congelado, fuente para 720 y 1080 | 60 fps en el menú; CPU del menú < 2 ms por cuadro en la consola; probado en 1080p, 720p, 480p 16:9, 480p 4:3 y 480i | 4-6 días |
| **5. Imágenes** | Iconos de los botones, dibujo del mando, cuadrícula de retratos y miniaturas de escenarios capturados del juego del usuario | Revisión con capturas; prueba en la consola con mando real | 1 semana |

La 2 y la 3 se pueden juntar: al pasar cada pantalla al modelo declarativo, sus textos van directo a las tablas.

## 9. Cómo probar sin la consola

- **Host x86 del menú** (crece desde `build/mbench/bench.c`): compila `menu.c` + `ui.c` con mandos simulados por guion
  (p. ej. `"30:down,45:down,60:cross"`) y guarda un PNG por pantalla.
- `scripts/menu_shots.sh`: todas las pantallas × todos los idiomas → `build/menu_shots/<idioma>/<pantalla>.png`, para revisar
  de un vistazo y comparar antes/después (la fase 1 debe dar imágenes idénticas).
- Medición de tiempos en x86 como referencia relativa (no absoluta: la PPU es más lenta).
- En la consola: la línea de la fase 0 en `cvs2_rsx.txt`.

## 10. Riesgos

- **Memoria de video**: las mallas del RSX ya ocupan 24 MB y la arena de texturas otros tantos. Las capas del menú a 640×480
  ARGB son 1,2 MB cada una; a 1280×720, 3,5 MB. Cabe, pero hay que sumarlo y liberarlo al volver al juego.
- **Estado del RSX compartido** con el renderer del juego (menú dentro del juego): guardar y restaurar el estado, o dibujar el menú
  con un camino aparte después del cuadro del juego.
- **Regresiones en la edición de perfiles** al pasar a datos: la lista de la sección 7 y las capturas x86 son la red.
- **480i**: el texto pequeño y las líneas finas parpadean; hay que probarlo en un televisor de verdad (sección 5b).
- **Imágenes del juego**: nunca en el repo; solo arte propio o capturas en la consola del usuario.

## 11. Preguntas abiertas

1. ¿Quién revisa el portugués (y el inglés)? La primera versión la puedo escribir yo, pero conviene que lo lea alguien nativo.
2. Retratos del juego: ¿la captura se hace sola la primera vez que se entra al entrenamiento (unos segundos de espera, como
   las portadas), o con una opción explícita en Opciones?
3. ¿Se prueba 480i con un televisor de tubo o una capturadora? Es la salida más exigente para el texto.
