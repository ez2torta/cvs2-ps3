# Estudio de usabilidad del menú (antes de rediseñar)

Fecha: 2026-12-03. Base: el código de `ps3/wasm_port/menu.c` y `app_ps3.c` en la build 73 (v0.4-exp). Método: recorrido de
cada pantalla, conteo de pulsaciones para las tareas típicas, y medición de los textos con las métricas reales de la fuente
(`build/mbench/width.c`, no versionado). No hubo pruebas con usuarios: es una revisión experta, y las conclusiones son
hipótesis a confirmar con quien juegue.

Plan de rediseño que sale de aquí: `docs/PLAN-MENU-I18N.md`.

## 1. El mapa actual

```
Menú de arranque (antes de cargar el juego)
├─ JUGAR ............................. modo arcade (apaga la sesión de entrenamiento si estaba activa)
├─ ENTRENAMIENTO ..................... lista de 10 elementos
│   ├─ Sesión 1v1: personajes, groove, ratio y escenario...   → pantalla de 2 columnas
│   │   ├─ [col. jugador 1 | col. jugador 2]  Personaje / Groove / Ratio   (△ cambia de columna)
│   │   ├─ Escenario
│   │   ├─ EMPEZAR entrenamiento 1v1
│   │   ├─ Volver al modo normal (reinicia el juego)
│   │   └─ Atrás
│   ├─ Lectura en pantalla · Medidor de frames · Cajas de golpe · Tabla de datos
│   ├─ Rival (dummy) · Vida infinita · Barra de super llena · Reloj detenido
│   └─ Atrás
├─ 1P  ◄ perfil ►  (✕ edita: 13 elementos → Botones y atajos: 15 salidas → captura)
├─ 2P  ◄ perfil ►  (igual)
├─ Opciones (8) → Opciones avanzadas (5), Créditos
└─ Salir del juego

Menú dentro del juego (SELECT sostenido 1,5 s): el mismo árbol, con CONTINUAR en vez de JUGAR y,
si hay sesión de entrenamiento, un 7.º elemento "MODO ARCADE (reinicia el juego)".
```

## 2. Tareas y pulsaciones (hoy)

Contando desde la pantalla donde empieza la tarea, con los valores de fábrica, sin errores y por el camino más corto (las listas dan la vuelta: desde la primera fila, ↑ lleva a la última). ✕ ○ △ son los botones;
"SELECT 1,5 s" es mantenerlo, y no se cuenta como pulsación.

| # | Tarea | Pulsaciones hoy | Pantallas |
|---|---|---|---|
| T1 | Empezar el entrenamiento con la última configuración (desde el arranque) | ↓ ✕ ✕ ↑ ↑ ↑ ✕ = **7** | 3 |
| T2 | Lo mismo, pero el rival pasa de Cammy a Ryu | ↓ ✕ ✕ △ ◄×12 (los 48 personajes, uno a uno) ↑×3 ✕ = **20** | 3 |
| T3 | En plena pelea de entrenamiento, encender las cajas de golpe y volver | SELECT 1,5 s, ↓ ✕ ↓ ↓ ↓ ✕ ○ START = **8 + espera** | 2 |
| T4 | En plena pelea, cambiar el comportamiento del rival | SELECT 1,5 s, ↓ ✕ ↓×5 ► ○ START = **10 + espera** | 2 |
| T5 | Cambiar de escenario en el entrenamiento | SELECT 1,5 s, ↓ ✕ ✕ ↓×3 ►… ↓ ✕ → **reinicia el juego entero** | 3 |
| T6 | Dejar el entrenamiento y volver al arcade (en el juego) | SELECT 1,5 s, ↑ ✕ = **2 + espera** (o por la pantalla de sesión, con otro nombre) | 1 |
| T7 | Cambiar el perfil del 1P | ↓ ↓ ► = **3** | 1 |
| T8 | Asignar B1 a otro botón y guardar (perfil de fábrica) | ↓ ↓ ✕ ↑×5 ✕ ↓×4 ✕ (botón) ○ ↓ ✕ START (teclado) = **19** | 4 |
| T9 | Restaurar valores de fábrica | ↑ ↑ ✕ ↑ ↑ ✕ = **6, sin confirmación** | 2 |
| T10 | Cambiar la salida de video estando en el juego | SELECT 1,5 s, ↑ ↑ ✕ ↑×3 ✕ ► ○ ○ START = **10** → **reinicia sin avisar** | 3 |

Cambiar de perfil (T7) y volver al arcade (T6) están bien resueltos. **El entrenamiento es lo más caro**: la tarea más común (T1) son 7
pulsaciones y 3 pantallas, y hay que saber que conviene subir en vez de bajar; y las de durante la pelea (T3, T4) obligan a entrar dos niveles y salir a mano.

## 3. Hallazgos

Gravedad: **alta** = hace fallar o perder trabajo; **media** = confunde o hace perder tiempo a menudo; **baja** = detalle.

### Entrenamiento

| # | Hallazgo | Gravedad |
|---|---|---|
| E1 | **ENTRENAMIENTO lleva a una lista de ajustes, no a entrenar.** Lo que la gente busca (empezar una pelea 1v1) es el primer elemento de esa lista, que abre *otra* pantalla, y ahí EMPEZAR es la 5.ª fila. El modelo mental ("entro y entreno") no coincide con el árbol. | alta |
| E2 | **△ para cambiar de columna (jugador 1 / jugador 2)** es un gesto escondido y poco común. ◄ ► no sirven para eso porque cambian el valor. Las filas de abajo (Escenario, EMPEZAR...) ocupan las dos columnas, así que la columna "activa" solo vale para 3 de las 7 filas. | alta |
| E3 | **Elegir personaje recorriendo 48 nombres uno a uno** con ◄ ►, sin imagen. Con el menú lento, la repetición de teclas va despacio (ver el plan de rendimiento): llegar a un personaje lejano cuesta mucho. | media |
| E4 | **Los textos de ayuda no caben**: las 4 líneas de ayuda de la lista de entrenamiento se salen por la derecha (sobran 25, 190, **507** y 98 px de 640) y la cuarta pisa el pie de página. En la pantalla de sesión se salen 2 de 3 (100 y 188 px). La información de colores del medidor y de las cajas, justo lo que hace falta para leerlos, no se ve entera. | alta |
| E5 | **En arcade, los ajustes de entrenamiento se pueden cambiar pero no hacen nada** (la lectura, las cajas y los trucos solo funcionan con la sesión activa). El encabezado lo dice, pero el menú del juego en arcade igual ofrece ENTRENAMIENTO → "Cajas de golpe: Sí", y no pasa nada. | media |
| E6 | **Dos nombres para lo mismo**: "Volver al modo normal (reinicia el juego)" en la pantalla de sesión, "MODO ARCADE (reinicia el juego)" en el menú principal del juego, y JUGAR / CONTINUAR. | media |
| E7 | **Cambiar personaje o escenario reinicia el proceso entero** y repite el arranque automático hasta la pelea. Es una limitación técnica de hoy (se arma la pelea pulsando por el jugador desde el arranque), no de interfaz; pero la interfaz no lo dice hasta la fila de abajo. | media |
| E8 | **Las acciones durante la pelea (T3, T4) están a 2 niveles** y obligan a salir a mano (○ y START). START no cierra el menú desde la lista de entrenamiento. | media |
| E9 | Nombres técnicos: "Lectura en pantalla (estado, S/A/R, ventaja)", "Tabla de datos". Quien no conoce la jerga no sabe qué enciende. | baja |

### Resto de menús

| # | Hallazgo | Gravedad |
|---|---|---|
| G1 | **El teclado de nombres no se puede cancelar**: ○ borra una letra y no hay "atrás". La única salida es guardar un perfil (viene escrito "Mi perfil"); con el nombre vacío, START no hace nada. Si entras sin querer (p. ej. "Guardar" en un perfil de fábrica, que te manda al teclado), acabas creando un perfil que no querías. | alta |
| G2 | **Restaurar valores de fábrica se aplica al instante**, sin confirmación (Borrar perfil sí pide confirmar). | alta |
| G3 | **Cambios que reinician el juego sin avisar**: en el menú del juego, cambiar el marco, la imagen 4:3/estirada, la resolución 2x, la salida de video, el sonido en hilo o los modelos 3D reinicia el juego al salir del menú. Solo "MODO ARCADE" dice "(reinicia el juego)". | alta |
| G4 | **○ no hace lo mismo en todas partes**: vuelve atrás en casi todo, no hace nada en la pantalla principal (ni siquiera cierra el menú del juego), y en el teclado borra. En Créditos vuelven ✕ y ○. | media |
| G5 | **Ayudas fijas**, no la del elemento elegido: 4 o 5 renglones que explican todo a la vez, varios cortados (E4). Además se sale la ayuda de la pantalla principal (144 px) y una de Opciones avanzadas (150 px). | media |
| G6 | **Guardar perfil es implícito**: los cambios se usan aunque no se guarden (marca "sin guardar"), y al salir del editor no se pregunta nada. Está bien para probar, pero no queda claro qué pasa con lo no guardado. | media |
| G7 | **◄ ► en 1P/2P de la pantalla principal cambia el perfil directamente**. Es rápido (T7), pero un toque sin querer cambia los controles sin aviso. Se puede dejar, con una animación o indicación clara. | baja |
| G8 | **Los atajos de depuración** (captura, modos, barrido) salen en la lista de botones aunque la depuración esté apagada. | baja |
| G9 | **"Pasar solas las pantallas iniciales"** no explica que además captura las portadas y congela unos segundos. Créditos está dentro de Opciones. | baja |
| G10 | **Salir del juego** desde el menú de arranque cierra sin confirmar. | baja |
| G11 | **La repetición de teclas depende de lo rápido que se dibuje** (cuenta vueltas del bucle, no tiempo): con el menú lento, mantener ↓ tarda en empezar a repetir y luego repite despacio. Es la raíz de la sensación de "poco responsivo" junto con el dibujo por software. | alta |

## 4. Propuesta de estructura

### Convenciones para todos los menús

- **✕** acepta o cambia; **○** vuelve atrás **siempre** (en la pantalla principal del juego, cierra el menú y sigue); **START**
  juega o continúa desde cualquier pantalla; **△** es una acción secundaria que el pie de página dice cuál es; **□** borra en el
  teclado. ◄ ► cambia el valor de la fila elegida.
- **Ayuda del elemento elegido**, en un panel o una línea que cambia con el cursor; nunca texto que no quepa (lo comprueba el
  script de i18n del plan).
- **Lo que reinicia el juego lleva un icono ↻** en su fila, y al salir del menú con cambios así se pregunta: "Estos cambios
  reinician el juego: Aplicar ahora / Deshacer / Seguir en el menú".
- **Confirmar lo destructivo**: Restaurar, Borrar perfil, Salir.
- **Un solo nombre por cosa**: "Arcade" (el juego normal) y "Entrenamiento".

### Menú de arranque

```
JUGAR (arcade)
ENTRENAMIENTO   → directamente la pantalla de la sesión, con el cursor en EMPEZAR
CONTROLES       → 1P y 2P como hoy (◄ ► cambia el perfil, ✕ edita)
OPCIONES        → Pantalla · Idioma · Avanzadas · Créditos · Restaurar (con confirmación)
Salir (con confirmación)
```

**Pantalla de entrenamiento (nueva):** una sola columna, sin △:

```
Jugador 1   [retrato]  Kyo          ◄ ►   ✕ abre la cuadrícula de retratos
            Groove K · Ratio 1      ◄ ►
Jugador 2   [retrato]  Cammy        ◄ ►
            Groove C · Ratio 2      ◄ ►
Escenario   [miniatura] China       ◄ ►   ✕ abre la lista con miniaturas
Rival       Guarda de pie           ◄ ►
▶ EMPEZAR                                  ← el cursor empieza aquí
Ajustes de la vista...                     (lectura, medidor, cajas, tabla, trucos)
```

- La configuración se recuerda; el cursor empieza en EMPEZAR: **T1 pasa de 7 a 3 pulsaciones** (↓ ✕ ✕).
- **Cuadrícula de retratos** para elegir personaje (como la selección del juego; los retratos salen del juego del usuario):
  T2 pasa de 21 a ~10.
- El comportamiento del rival sube a esta pantalla porque es de las cosas que más se cambian.

### Menú dentro del juego

Distinto según el modo, y corto:

```
En arcade:                         En entrenamiento:
CONTINUAR                          CONTINUAR
Controles...                       Cajas de golpe        Sí / No
Opciones...                        Medidor de frames     Sí / No
Entrenamiento...  ↻                Lectura (estado, ventaja)  Sí / No
Salir del juego                    Rival                 ◄ Guarda de pie ►
                                   Trucos...             vida · super · reloj
                                   Cambiar personajes o escenario...  ↻
                                   Controles...
                                   Opciones...
                                   Volver al arcade  ↻
                                   Salir del juego
```

- **T3 pasa de 8 a 3** (SELECT 1,5 s, luego ↓ ✕ START) y **T4 de 10 a 6** (↓×4 ► START). Los ajustes se aplican al momento, como hoy.
- En arcade no aparecen los ajustes que no harían nada (E5).
- Los tres trucos van en una fila ("Trucos...") porque 13 filas no caben en la pausa (lo mostró la maqueta).
- Maqueta navegable y capturas en todas las salidas: `docs/mockups/` (`index.html` es la galería).

### Tabla de antes y después

| Tarea | Hoy | Propuesta |
|---|---|---|
| T1 empezar entrenamiento | 7 | 3 |
| T2 cambiar rival y empezar | 20 | ~10 |
| T3 cajas durante la pelea | 8 + espera | 3 + espera |
| T4 cambiar el rival durante la pelea | 10 + espera | 6 + espera |
| T6 volver al arcade | 2 + espera | 3 + espera (↑ ✕ y confirmar), con un solo nombre |
| T9 restaurar | 6, sin confirmar | 7, con confirmación |
| T10 salida de video en el juego | reinicia sin avisar | pregunta antes de reiniciar |

## 5. Para más adelante (no es de interfaz)

- **Cambiar personaje o escenario sin reiniciar el proceso** (E7): volver a la selección del juego desde la pelea en vez de
  relanzar `game.self`. Es investigación sobre el juego, no sobre el menú.
- **Reiniciar posiciones** durante el entrenamiento (función típica que hoy no existe).
- **Pruebas con personas**: pedirle a 2-3 jugadores que hagan T1-T4 sin ayuda y anotar dónde dudan.
