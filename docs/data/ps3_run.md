# Probar en la PS3 (v16)

## Que lleva el paquete

`build/ps3_bench/cvs2_bench.pkg` (34 794 272 bytes, md5
`8ec6021bb2355516e5ffab485770aa76`):

- arranca el juego real con el backend C y `gfx_stub` (no dibuja);
- **icono propio** (`ps3/bench_ps3/ICON0.png`, 320x176);
- **capa de ficheros por llamadas lv2** (`sysLv2FsOpen/Read/LSeek64/FStat/Close`):
  `fopen` de newlib no funciona en este entorno, y por eso la v19 no veia los
  datos (`data adxf=0 cd=0` con los AFS ya copiados);
- **lleva el parche de diagnostico de la transicion** (`scripts/diag_trans.sh`):
  `flTransSS` recibe el flujo de sprites vacio y su `count=0` hace que el bucle
  `while (--n)` de 2^32 vueltas.  El parche fuerza `count=1` (la transicion es
  cosmetica) y es lo que permite llegar a una escena real.  **No es el port**:
  el build limpio se hace sin `CVS2_DIAG_TRANS`;
- banco VU1 nativo (interprete vs `vurec`) al principio;
- **capa CD/DVD y ADXF reales** si los datos están en el USRDIR; si no,
  se comporta exactamente como v13/v14 (stubs);
- escribe el resultado en `/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt`
  (también en `/dev_hdd0/tmp/` y `/dev_hdd0/`);
- **objetivo de frames**: 300 sin datos (compuerta 1.8) y **3000 con datos**,
  para que el arranque con todo llegue a la escena 3D.  Se puede forzar con
  `/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.cfg`:

      frames=8000

- **detector de bloqueo**: si el juego se queda más de 20 s dentro del mismo
  frame, escribe `PARCIAL ...`, la línea `stuck fn=... ra=... sp=...` y sale,
  en vez de quedarse colgado sin datos.

## Instalar

```
FTP 192.168.1.110  (anonimo)
  cd /dev_hdd0/packages
  borrar cvs2_bench*.pkg
  put build/ps3_bench/cvs2_bench.pkg  cvs2_bench_v16.pkg
```

Y en la PS3: instalar el `.pkg` y lanzar **CvS2 PS3 Bench**.

## Modo A: sin datos (medida limpia de logica)

Nada más instalar. El log acaba con:

```
frames=300 calls=211840 calls_frame=686.2 total_us=... ms_frame=... fault=0
dma: ch1 sends=... mpg=0/0w mscal=0 ...
data adxf=0 cd=0
```

`mscal=0` es esperado: sin datos no hay microcódigo VU1 que ejecutar.

La salida incluye ahora (cada 30 frames y al final):

```
running frames=... us_frame=... mscal=<total> d_mscal/frame=<x> d_unpack/frame=<y> d_vif1/frame=<z>
vu1 mscal=<total> mscal_frame=<x> mpg_uploads=<u> mpg_words=<w> unpack_v4=<v> vif_words=<n>
```

`d_mscal/frame` es el número de programas VU1 lanzados por frame en ese tramo:
ese es el dato que dice cuánto VU1 ejecuta de verdad una escena 3D.

## Modo B: con datos (VU1 real)

Copiar al USRDIR del juego (crear `PS2/` si no existe):

```
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/0FLIST.DIR
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/AFS00.AFS
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/AFS01.AFS
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/AFS02.AFS
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/AFS03.AFS
/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/disc.iso     (la ISO completa)
```

Son ~285 MB. El log debe mostrar entonces:

```
[cd] \PS2\0FLIST.DIR;1 -> lba=... size=44
[cd] \PS2\AFS00.AFS;1  -> lba=... size=93315072
...
DVCI: Total N files.
data adxf=1 cd=1
dma: ... mscal=<N> unpack(v4_32=<M>) mpg=<K>/<W>w
```

Ese `mscal` y el volcado de DMA son el dato que falta: cuánto VU1 ejecuta una
escena 3D real.

## Si algo va mal

- `data adxf=0 cd=0` con los ficheros copiados: revisar nombres exactos
  (`AFS00.AFS` en mayúsculas) y que estén en `USRDIR/PS2/`.
- La ISO sólo hace falta para el DVCI (`0flist.dir`); sin ella el DVCI falla
  pero ADXF sigue funcionando.
- El watchdog escribe cada segundo
  `alive frames=... calls=... fn=... sp=...`; si se queda clavado, ese `fn`
  dice dónde.
