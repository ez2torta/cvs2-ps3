# Probar en la PS3 (v16)

## Que lleva el paquete

`build/ps3_bench/cvs2_bench.pkg` (35 040 928 bytes, md5
`22328a83e5b80754ab060f46db6b0d8a`):

- arranca el juego real con el backend C y `gfx_stub` (no dibuja);
- banco VU1 nativo (interprete vs `vurec`) al principio;
- **capa CD/DVD y ADXF reales** si los datos están en el USRDIR; si no,
  se comporta exactamente como v13/v14 (stubs);
- escribe el resultado en `/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt`
  (también en `/dev_hdd0/tmp/` y `/dev_hdd0/`).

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
