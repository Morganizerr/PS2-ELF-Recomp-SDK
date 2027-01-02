# Audit v0.19.1 — generated function dispatch and Android export

## Defect found

The static recompiler emitted individual guest functions, but did not emit a registration table for `EeRuntime::DispatchCall`. Generated calls could therefore reach `DispatchCall` without a complete generated-function mapping. In addition, the Android ZIP exporter searched only for `region_*` wrappers with the older function signature, while current output used `func_*` functions with a `[[maybe_unused]]` parameter annotation. This meant the Android export parser could reject current compiler output or fail to preserve the runtime function map.

## Changes

1. Every generated guest function is recorded with its guest virtual address and sanitized C++ function name.
2. The generated translation unit emits `RegisterGeneratedFunctions(EeRuntime&)`, registering every emitted function with `EeRuntime::RegisterFunction`.
3. Sanitized C++ function-name collisions receive an address suffix.
4. Local labels conservatively identified by the CFG receive compile-time-dead goto references, avoiding unused-label warnings without changing runtime control flow.
5. Android export parser accepts both old `region_*` and current callable function signatures, extracts registration calls, and writes `generated/registry.cpp`.
6. The native-port template initializes the EE runtime and calls the registration function.
7. The host export smoke test registers a synthetic generated function, dispatches it, and verifies the expected GPR write.
8. Added a two-pass PT_LOAD loader with file-range, memory-range, `memsz >= filesz`, and executable-entry validation. It loads segment bytes and zero-fills BSS only after the complete segment table passes validation.
9. Generated Android project adds BOOT ELF document selection, segment loading, and a one-shot entry-point dispatch smoke action.

## Validation

- CMake Release core build with GCC 14.2 and warnings-as-errors: PASS.
- CLI version: `ps2recomp 0.19.1`.
- HMSTH BIN recompilation: PASS; 4,089 generated functions, 363,095 translated instructions, 4,905 unsupported occurrences.
- Generated function signature parser: 4,089 functions detected.
- Generated dispatch registration parser: 4,089 registrations; all registered C++ names match generated function declarations.
- Full generated HMSTH C++ syntax check with Clang C++20, `-Wall -Wextra -Wpedantic -Werror`: PASS.
- Generated registry C++ syntax check: PASS.
- Embedded Android template source synchronization check: PASS.
- Host template build, generated dispatch smoke test, and ELF PT_LOAD/BSS loader smoke test: PASS.
- Kotlin export-regex regression: PASS.

## Explicit limitations

This is dispatch integration, not full game runtime completion. The generated project can now load a standalone BOOT ELF's PT_LOAD segments and dispatch its entry once. It still needs direct BIN/CUE boot, a persistent game execution loop, complete initial hardware state, and PS2 device/service behavior. Unsupported instructions remain and export readiness remains false. No Android APK or retail-game gameplay test was performed.
