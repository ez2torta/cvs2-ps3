# Publicar una versión

1. Probar en consola la build (`scripts/release.sh --pkg`) y revisar `launcher.txt` y `cvs2_rsx.txt`.
2. `git tag -a ps3-vX.Y -m "..."` sobre el commit probado y subir la etiqueta.
3. Archivos de la release (de `build/release/`): `cvs2_arcade.pkg` (instalable), `game_full.bin` (renombrar a `patch.bin` para actualizar por FTP una instalación vieja) y `SHA256SUMS` (`sha256sum cvs2_arcade.pkg game_full.bin > SHA256SUMS`).
4. En GitHub → Releases → *Draft a new release* con la etiqueta, estas notas y los tres archivos. Las notas llevan: qué cambió, cómo instalar (enlace a `docs/PLAYING.md`), el aviso de que **no incluye el juego** y la línea de la AGPL con el commit de gibletto usado.
5. El código fuente correspondiente es el árbol de la etiqueta (AGPL-3.0, sección 6): no borrar etiquetas de releases publicadas.
