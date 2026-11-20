# Llamadas sce* por archivo de src/ (generado)

| archivo | llamadas sce* | funciones distintas |
|---|---|---|
| src/gs.c | 137 | 57 |
| src/rt.c | 62 | 30 |
| src/snd.c | 25 | 12 |
| src/mc.c | 23 | 14 |
| src/bench.c | 19 | 19 |
| src/crash.c | 10 | 11 |
| src/pad.c | 8 | 8 |
| src/adxf.c | 8 | 5 |
| src/tsnd.c | 1 | 1 |

## Familias (prefijo) y funciones distintas

Total de funciones sce* distintas: 100

- sceGu: 38
- sceKernel: 26
- sceIo: 15
- sceDisplay: 4
- scePower: 3
- sceCtrl: 3
- sceAudio: 3
- sceSif: 2
- scePad: 2
- sceGs: 2
- sceRtc: 1
- sceGe: 1

## Lista completa

```
sceAudioSRCChRelease
sceAudioSRCChReserve
sceAudioSRCOutputBlocking
sceCtrlPeekBufferPositive
sceCtrlSetSamplingCycle
sceCtrlSetSamplingMode
sceDisplayGetFrameBuf
sceDisplayGetVcount
sceDisplaySetFrameBuf
sceDisplayWaitVblankStart
sceGeListSync
sceGsSetDefDBuffDc
sceGsSyncVCallback
sceGu
sceGuAlphaFunc
sceGuBlendFunc
sceGuCheckList
sceGuClear
sceGuClearColor
sceGuClearDepth
sceGuClutLoad
sceGuClutMode
sceGuDepthBuffer
sceGuDepthFunc
sceGuDepthMask
sceGuDisable
sceGuDispBuffer
sceGuDisplay
sceGuDrawArray
sceGuDrawBuffer
sceGuDrawBufferList
sceGuEnable
sceGuFinish
sceGuGetMemory
sceGuInit
sceGuOffset
sceGuScissor
sceGuSendCommandf
sceGuSendCommandi
sceGuSendList
sceGuShadeModel
sceGuStart
sceGuSwapBuffers
sceGuSync
sceGuTexFilter
sceGuTexFlush
sceGuTexFunc
sceGuTexImage
sceGuTexMode
sceGuTexWrap
sceGuViewport
sceIo
sceIoClose
sceIoDclose
sceIoDopen
sceIoDread
sceIoGetstat
sceIoLseek
sceIoLseek32
sceIoMkdir
sceIoOpen
sceIoRead
sceIoRemove
sceIoRename
sceIoRmdir
sceIoWrite
sceKernelAllocPartitionMemory
sceKernelCpuResumeIntr
sceKernelCpuSuspendIntr
sceKernelCreateSema
sceKernelCreateThread
sceKernelDcacheWritebackAll
sceKernelDcacheWritebackRange
sceKernelDelayThread
sceKernelDeleteSema
sceKernelDeleteThread
sceKernelDevkitVersion
sceKernelExitGame
sceKernelGetBlockHeadAddr
sceKernelGetSystemTimeLow
sceKernelGetThreadId
sceKernelGetThreadStackFreeSize
sceKernelLoadModule
sceKernelMaxFreeMemSize
sceKernelPollSema
sceKernelReferThreadStatus
sceKernelSignalSema
sceKernelSleepThread
sceKernelStartModule
sceKernelStartThread
sceKernelTotalFreeMemSize
sceKernelWaitSema
scePadGetState
scePadInfoMode
scePowerGetBusClockFrequency
scePowerGetCpuClockFrequency
scePowerSetClockFrequency
sceRtcGetCurrentClockLocalTime
sceSifLoadModule
sceSifRebootIop
```
