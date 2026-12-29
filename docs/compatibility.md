# Compatibility & Feature Matrix (v0.5.1)

| Category | Status |
| --- | --- |
| Clean-room synthetic ELF32 & homebrew tests | Implemented & Verified |
| PS2 ELF32 analysis & ISO9660 `BOOT2` extraction | Implemented |
| R5900 core integer/shift/branch/load-store/MMI/COP1 subset | Implemented & Differential-Tested |
| Branch delay slots & branch-likely nullification | Implemented & Differential-Tested |
| COP2 / VU0 macro instructions (`LQC2`/`SQC2`/`QMFC2`/`QMTC2`) | Unsupported (diagnosed explicitly) |
| VU1 microprogram execution & VIF1 unpacking | Planned |
| Full IOP R3000A execution & IRX HLE | Planned |
| SPU2 ADPCM decoding & AAudio/Oboe output | Planned |
| Commercial PS2 game compatibility | Unsupported |
