# Engineering Audit — v0.10.1

## Scope of this package

This is a verified runtime-safety and IOP-interpreter hardening update. It is **not** the completion of the A–E native-porting roadmap and must not be described as a complete PS2 game porting toolchain.

### Implemented in this update

- IOP RAM address translation now accepts only the documented 2 MiB KUSEG, KSEG0 and KSEG1 aliases. Arbitrary addresses (including MMIO-looking addresses) no longer wrap into RAM through a low-bit mask.
- Byte-range reads/writes use the same alias translation and reject ranges crossing the 2 MiB boundary.
- Word reads/writes reject unaligned accesses and invalid/cross-boundary ranges.
- The IOP R3000A subset interpreter now models the branch delay slot for BEQ/BNE/J/JAL/JR/JALR. JAL/JALR link addresses point after the delay slot.
- Added regression tests for invalid aliases, alias consistency, range boundaries, branch delay slots and link addresses.

### Verification performed

- GCC C++20 syntax check with `-Wall -Wextra -Wpedantic -Werror`: PASS.
- Host CMake Release configure/build with warnings-as-errors: PASS.
- Standalone IOP RAM alias and branch-delay smoke executable: PASS.
- GoogleTest suite: NOT RUN (GoogleTest is not installed in this environment).
- Android Gradle/NDK APK build: NOT RUN (Gradle/Android SDK toolchain unavailable in this environment).
- Retail PS2 game validation: NOT PERFORMED.

## A–E roadmap status (truthful boundary)

| Workstream | Status after this update | Still required |
|---|---|---|
| A. R5900 ISA and native ARM64 backend | Partial | Exhaustive instruction semantics, delay-slot/exception validation, VU/COP2 coverage and direct ARM64 code emission. Current generated C++ still uses EE runtime helpers. |
| B. IOP IRX loader and module lifecycle | Partial | ET_REL section allocation, MIPS relocations, symbol/import/export resolution, dependency ordering and verified IRX start/stop ABI. Current loader maps ET_EXEC only. |
| C. EE/IOP services and PS2 system runtime | Partial | Real CDVD/FILEIO, SIF/RPC service implementations, DMA timing and system-module compatibility. LOADFILE remains unsupported rather than falsely acknowledged. |
| D. GS/VU/SPU2 graphics and audio | Partial | Complete GS/Vulkan path, VU microprogram compatibility, SPU2 hardware behavior and Android audio output validation. |
| E. Android per-game export and standalone APK | Partial | Generated project must compile, link a native ARM64 game build, package assets/services, and pass homebrew plus retail-game validation. Existing export remains a scaffold. |

## Release decision

v0.10.1 is a hardening release. It improves IOP memory correctness and control-flow behavior, but it does not satisfy the end goal of standalone native PS2 game ports. Do not mark A–E complete until each remaining requirement above has implementation and automated/device evidence.
