# Upstream

## El port actual: gibletto/cvs2-naomi-dc

El código del juego es el de [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc) (AGPL-3.0), commit `a805a676f18d33135a68c74daef7ce24de09a479` ("Capcom vs. SNK 2 0.3"). `scripts/setup_naomi.sh` lo clona en `build/gib/repo` y aplica `ps3/naomi/upstream.patch` (nuestros cambios: corrutinas y división por cero para wasm, anfitrión de sonido, capa de placa, mallas del GPU). Para subir de versión: cambiar el commit en el script, regenerar el parche (`git add -N` de los archivos nuevos y `git diff --binary`) y reprobar. Este repositorio no contiene datos del juego.

---

## Historia: código de PSP (intento anterior, abandonado)

Este repo **no incluye** el código de PSP ni datos del juego. `upstream/` está en `.gitignore`.

## Versión soportada

| Campo | Valor |
|---|---|
| Nombre | cvs2src r16 |
| Commit upstream | `2939829` (según su `BUILD.md`) |
| Archivo recibido | `cvs2src.rar`, sha256 `daeff282d50a36aa3ad1151c17597cd0a2f36e9ee7de9619bd555a0deb2923cd` |
| Ejecutable del juego | `SLUS_202.46` NTSC-U v1.01, md5 `c3d7795d6609aa66d6c39deb45e6cfdd`, sha256 `46ab088ecadb7b4542c397bdd63747931260dbc040f08fa2fca8593e3e1dad2d`, 4854308 bytes |
| Licencia del fuente | **no se encontró archivo LICENSE** en el árbol recibido. No redistribuir sin permiso del autor |

Tareas probadas con este hash: Fase 0, 1.0, 1.1, 1.2, 1.3, 1.4 y el subconjunto entero de 1.5
(ver `PHASE1-STATUS.md`).

## Cómo enlazarlo

    ln -s /ruta/a/cvs2src upstream        # o: scripts/setup.sh /ruta/a/cvs2src

`upstream/fs/SLUS_202.46` y `upstream/fs/PS2/` los pone el usuario desde su propio disco.

## Reglas

1. No se edita nada dentro de `upstream/`. Los cambios van en `ps3/`, `plat/` o `tools/`.
2. Se anota aquí el hash de upstream con el que se probó cada tarea.
3. Para actualizar: `scripts/update_upstream.sh <ruta-nueva>`. Si el sha256 de `game.S` cambia respecto a `baseline/`, el
   script lo informa y no sobrescribe la línea base sin confirmación.
4. Si upstream añade llamadas a `sce*` nuevas, aparecen como símbolos sin definir al enlazar: son tareas pendientes.

## Contacto con el autor

El refactor frontend/backend de la tarea 1.3 está pensado para proponerse como PR pequeño y sin cambios funcionales.
Si lo acepta, el backend de PS3 se mantiene como archivo independiente y se rompe menos con sus cambios.
