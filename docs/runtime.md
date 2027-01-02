# EE Runtime & Subsystems

| Subsystem | Status | Notes |
| --- | --- | --- |
| **EE Runtime & Interpreter** | Partially Implemented | 128-bit GPRs, 32 MB RAM + 16 KB Scratchpad, HI/LO + HI1/LO1, COP0, COP1, `ExecutionMode` (`NativeRecompiled`/`InterpreterFallback`/`Mixed`), `RunInterpreter`, tracing, `EeStats`, exceptions, generated-function dispatch, ELF PT_LOAD/BSS loader |
| **VU0 / VU1** | Partially Implemented | VF00/VI00 hardwiring, `VAdd`/`VSub`/`VMul`, broadcast ops, `VMAdd`/`VMSub`, ACC/Q/P/I, micro/data memory R/W. Microprogram execution loop planned |
| **DMA** | Partially Implemented | 10-channel controller, normal transfer, source-chain tag decoding (`REFE`, `CNT`, `NEXT`, `REF`, `REFS`, `CALL`, `RET`, `END`) |
| **SIF** | Partially Implemented | RPC server registry, CMD handler registry, call/miss telemetry |
| **IOP** | Partially Implemented | 2 MB RAM R/W, GPR/PC state, module registry/lookup. R3000A execution loop planned |
| **GIF** | Partially Implemented | `GifTag` decoding and `GifPacketDecoder` (`PACKED`/`A+D`/`REGLIST`/`IMAGE`) |
| **GS** | Partially Implemented | Register state, RGBA32 framebuffer, point/sprite/triangle software rasterization, `TRXDIR` upload count |
| **SPU2** | Partially Implemented | 2x24 voice state, 2 MB RAM R/W, stereo silence mixer (`MixSamples`). ADPCM decode planned |
| **CDVD** | Implemented (ISO9660) | Streaming directory walk and `SYSTEM.CNF` `BOOT2` extraction |
