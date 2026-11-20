# Inventario del recompilador (generado)

Entrada: `/media/sda1/Games/CvS2/extracted/cvs2src/fs/SLUS_202.46`  
Base 0x100000, filesz 0x2f1f00, memsz 0x46b300, CODE_END 0x36b048, SPLIT 0x3efc70

| Funciones | Cantidad |
|---|---|
| total | 13902 |
| recompiladas | 13105 |
| HLE (reemplazadas por código nativo) | 609 |
| no traducibles (stub) | 188 |

Instrucciones en funciones recompiladas: 590264

## Clases de instrucción (`i.k` del decodificador de upstream)

| clase | n | % |
|---|---|---|
| N | 370365 | 62.75 |
| BR | 59448 | 10.07 |
| MOVE | 40214 | 6.81 |
| JAL | 37177 | 6.30 |
| LD | 24514 | 4.15 |
| SD | 21456 | 3.63 |
| JR | 12135 | 2.06 |
| BITI | 9809 | 1.66 |
| CMPI | 3513 | 0.60 |
| DSHI | 3208 | 0.54 |
| BIT | 2509 | 0.43 |
| CMP | 2023 | 0.34 |
| J | 1364 | 0.23 |
| JALR | 1035 | 0.18 |
| MOVC | 487 | 0.08 |
| MULT | 253 | 0.04 |
| BC1 | 226 | 0.04 |
| DADDI | 204 | 0.03 |
| FACC | 129 | 0.02 |
| NOP | 50 | 0.01 |
| DADD | 42 | 0.01 |
| LWU | 29 | 0.00 |
| ULD | 17 | 0.00 |
| USD | 17 | 0.00 |
| MULT1 | 16 | 0.00 |
| FCVTW | 13 | 0.00 |
| DSHV | 11 | 0.00 |

## Opcode mayor (6 bits altos)

| op | n |
|---|---|
| 0x00 | 106396 |
| 0x09 | 98763 |
| 0x03 | 37177 |
| 0x1c | 36470 |
| 0x04 | 36363 |
| 0x28 | 32140 |
| 0x20 | 25721 |
| 0x0f | 24820 |
| 0x23 | 22658 |
| 0x1e | 22400 |
| 0x1f | 19447 |
| 0x2b | 16910 |
| 0x05 | 16174 |
| 0x11 | 15357 |
| 0x31 | 12158 |
| 0x39 | 10611 |
| 0x29 | 10168 |
| 0x24 | 9583 |
| 0x21 | 8854 |
| 0x0c | 5735 |
| 0x0d | 3681 |
| 0x01 | 3434 |
| 0x0a | 2835 |
| 0x37 | 2114 |
| 0x3f | 2009 |
| 0x25 | 2009 |
| 0x14 | 1691 |
| 0x02 | 1364 |
| 0x07 | 785 |
| 0x0b | 678 |
| 0x15 | 634 |
| 0x0e | 393 |
| 0x06 | 336 |
| 0x19 | 204 |
| 0x08 | 34 |
| 0x27 | 29 |
| 0x1a | 17 |
| 0x1b | 17 |
| 0x2c | 17 |
| 0x2d | 17 |
| 0x17 | 16 |
| 0x16 | 15 |
| 0x22 | 6 |
| 0x26 | 6 |
| 0x2a | 6 |
| 0x2e | 6 |
| 0x10 | 6 |

## Funciones que upstream no traduce (stub)

Operaciones más frecuentes en ellas (op, fn): (0x9,-):260, (0x0,0):216, (0x0,8):194, (0x0,12):136, (0x0,45):108, (0xd,-):97, (0x4,-):68, (0x36,-):65, (0xf,-):62, (0x0,56):62, (0x5,-):60, (0x37,-):60

```
sceVu0ApplyMatrix                        102c10:d8a40000
sceVu0MulMatrix                          102c40:d8a40000
sceVu0OuterProduct                       102c88:d8a40000
sceVu0InnerProduct                       102ca8:d8840000
sceVu0Normalize                          102cd0:d8a40000
sceVu0TransposeMatrix                    102d18:71286488
sceVu0InversMatrix                       102d5c:d8a40030
sceVu0DivVector                          102dc0:d8a40000
sceVu0DivVectorXYZ                       102de0:d8a40000
sceVu0InterVector                        102e00:d8a40000
sceVu0AddVector                          102e28:d8a40000
sceVu0SubVector                          102e40:d8a40000
sceVu0MulVector                          102e58:d8a40000
sceVu0ScaleVector                        102e70:d8a40000
sceVu0TransMatrix                        102e88:d8c40000
sceVu0FTOI4Vector                        102ef0:d8a40000
sceVu0FTOI0Vector                        102f00:d8a40000
sceVu0ITOF4Vector                        102f10:d8a40000
sceVu0ITOF0Vector                        102f20:d8a40000
sceVu0UnitMatrix                         102f30:4be0012c
_sceVu0ecossin                           102f60:d9050000
sceVu0RotMatrixZ                         103004:48a83000
sceVu0RotMatrixX                         1030ac:48a83000
sceVu0RotMatrixY                         103154:48a83000
sceVu0ClampVector                        103220:d8a60000
sceVu0RotTransPersN                      1036b0:d8a40000
sceVu0RotTransPers                       103708:d8a40000
sceVu0InterVectorXYZ                     103770:d8a40000
sceVu0ScaleVectorXYZ                     1037a0:d8a40000
sceVu0ClipScreen                         1037b8:4be0012c
sceVu0ClipScreen3                        103800:4be0012c
sceVu0ClipAll                            103860:d8e80000
RFU000_FullReset                         103984:0000000c
ResetEE                                  103994:0000000c
SetGsCrt                                 1039a4:0000000c
RFU003                                   1039b4:0000000c
Exit                                     1039c4:0000000c
RFU005                                   1039d4:0000000c
LoadExecPS2                              1039e4:0000000c
ExecPS2                                  1039f4:0000000c
RFU008                                   103a04:0000000c
RFU009                                   103a14:0000000c
AddSbusIntcHandler                       103a24:0000000c
RemoveSbusIntcHandler                    103a34:0000000c
Interrupt2Iop                            103a44:0000000c
SetVTLBRefillHandler                     103a54:0000000c
SetVCommonHandler                        103a64:0000000c
SetVInterruptHandler                     103a74:0000000c
AddIntcHandler                           103a84:0000000c
AddIntcHandler2                          103a94:0000000c
RemoveIntcHandler                        103aa4:0000000c
AddDmacHandler                           103ab4:0000000c
AddDmacHandler2                          103ac4:0000000c
RemoveDmacHandler                        103ad4:0000000c
_EnableIntc                              103ae4:0000000c
_DisableIntc                             103af4:0000000c
_EnableDmac                              103b04:0000000c
_DisableDmac                             103b14:0000000c
SetAlarm                                 103b24:0000000c
ReleaseAlarm                             103b34:0000000c
_iEnableIntc                             103b44:0000000c
_iDisableIntc                            103b54:0000000c
_iEnableDmac                             103b64:0000000c
_iDisableDmac                            103b74:0000000c
iSetAlarm                                103b84:0000000c
iReleaseAlarm                            103b94:0000000c
CreateThread                             103ba4:0000000c
DeleteThread                             103bb4:0000000c
StartThread                              103bc4:0000000c
ExitThread                               103bd4:0000000c
ExitDeleteThread                         103be4:0000000c
TerminateThread                          103bf4:0000000c
iTerminateThread                         103c04:0000000c
DisableDispatchThread                    103c14:0000000c
EnableDispatchThread                     103c24:0000000c
ChangeThreadPriority                     103c34:0000000c
iChangeThreadPriority                    103c44:0000000c
RotateThreadReadyQueue                   103c54:0000000c
_iRotateThreadReadyQueue                 103c64:0000000c
ReleaseWaitThread                        103c74:0000000c
iReleaseWaitThread                       103c84:0000000c
GetThreadId                              103c94:0000000c
ReferThreadStatus                        103ca4:0000000c
iReferThreadStatus                       103cb4:0000000c
SleepThread                              103cc4:0000000c
WakeupThread                             103cd4:0000000c
_iWakeupThread                           103ce4:0000000c
CancelWakeupThread                       103cf4:0000000c
iCancelWakeupThread                      103d04:0000000c
SuspendThread                            103d14:0000000c
_iSuspendThread                          103d24:0000000c
ResumeThread                             103d34:0000000c
iResumeThread                            103d44:0000000c
JoinThread                               103d54:0000000c
RFU060                                   103d64:0000000c
RFU061                                   103d74:0000000c
EndOfHeap                                103d84:0000000c
RFU063                                   103d94:0000000c
CreateSema                               103da4:0000000c
DeleteSema                               103db4:0000000c
SignalSema                               103dc4:0000000c
iSignalSema                              103dd4:0000000c
WaitSema                                 103de4:0000000c
PollSema                                 103df4:0000000c
iPollSema                                103e04:0000000c
ReferSemaStatus                          103e14:0000000c
iReferSemaStatus                         103e24:0000000c
RFU073                                   103e34:0000000c
SetOsdConfigParam                        103e44:0000000c
GetOsdConfigParam                        103e54:0000000c
GetGsHParam                              103e64:0000000c
GetGsVParam                              103e74:0000000c
SetGsHParam                              103e84:0000000c
SetGsVParam                              103e94:0000000c
RFU080_CreateEventFlag                   103ea4:0000000c
RFU081_DeleteEventFlag                   103eb4:0000000c
RFU082_SetEventFlag                      103ec4:0000000c
RFU083_iSetEventFlag                     103ed4:0000000c
RFU084_ClearEventFlag                    103ee4:0000000c
RFU085_iClearEventFlag                   103ef4:0000000c
RFU086_WaitEvnetFlag                     103f04:0000000c
RFU087_PollEvnetFlag                     103f14:0000000c
RFU088_iPollEvnetFlag                    103f24:0000000c
RFU089_ReferEventFlagStatus              103f34:0000000c
RFU090_iReferEventFlagStatus             103f44:0000000c
RFU091                                   103f54:0000000c
EnableIntcHandler                        103f64:0000000c
iEnableIntcHandler                       103f74:0000000c
DisableIntcHandler                       103f84:0000000c
iDisableIntcHandler                      103f94:0000000c
EnableDmacHandler                        103fa4:0000000c
iEnableDmacHandler                       103fb4:0000000c
DisableDmacHandler                       103fc4:0000000c
iDisableDmacHandler                      103fd4:0000000c
KSeg0                                    103fe4:0000000c
EnableCache                              103ff4:0000000c
DisableCache                             104004:0000000c
GetCop0                                  104014:0000000c
FlushCache                               104024:0000000c
CpuConfig                                104034:0000000c
iGetCop0                                 104044:0000000c
iFlushCache                              104054:0000000c
iCpuConfig                               104064:0000000c
SetCPUTimerHandler                       104084:0000000c
SetCPUTimer                              104094:0000000c
SetOsdConfigParam2                       1040a4:0000000c
GetOsdConfigParam2                       1040b4:0000000c
GsGetIMR                                 1040c4:0000000c
iGsGetIMR                                1040d4:0000000c
GsPutIMR                                 1040e4:0000000c
iGsPutIMR                                1040f4:0000000c
SetPgifHandler                           104104:0000000c
SetVSyncFlag                             104114:0000000c
RFU116                                   104124:0000000c
_print                                   104134:0000000c
isceSifDmaStat                           104154:0000000c
isceSifSetDma                            104174:0000000c
isceSifSetDChain                         104194:0000000c
ExecOSD                                  1041c4:0000000c
Deci2Call                                1041d4:0000000c
PSMode                                   1041e4:0000000c
MachineType                              1041f4:0000000c
GetMemorySize                            104204:0000000c
sbrk                                     10440c:40116000
SyncDCache                               10460c:40106000
InvalidDCache                            10474c:40106000
DisableIntc                              1047dc:40106000
EnableIntc                               104844:40106000
DisableDmac                              1048ac:40106000
EnableDmac                               104914:40106000
setup                                    1049ec:0000000c
Copy                                     1049fc:0000000c
GetEntryAddress                          104a44:0000000c
iWakeupThread                            104ce8:0000000c
iSuspendThread                           104e00:0000000c
DIntr                                    10bf40:40036000
EIntr                                    10bf88:40026000
memchr                                   118e68:700a46e9
memcmp                                   118f20:704344c9
memset                                   119174:70081ee9
strcat                                   11aca8:70633b89
strchr                                   11ade0:70c65389
strcmp                                   11af60:70e74389
strcpy                                   11b0a8:71295389
strlen                                   11b204:70424389
strncat                                  11b340:70e74b89
strncmp                                  11b504:71295389
strncpy                                  11b6bc:70e74b89
```
