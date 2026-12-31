# Homebrew Lab & Game Preview (v0.9.0)

`PS2-ELF-Recomp-SDK` is a **static recompilation SDK**, not a conventional emulator. Homebrew Lab executes real loaded ELF32 R5900 binaries against the SDK runtime and halts honestly on any unsupported instruction (zero silent NOPs).

## Architecture
- `runtime/homelab/include/ps2sdk/homelab/homelab_session.hpp`: Integrated runtime session (`EeRuntime`, `GraphicsBridge`, `IopRuntime`, `SifInterface`, `Spu2State`, `IntcState`, `EeTimers`, `PadState`, ring-buffer Debug Console).
- `runtime/homelab/include/ps2sdk/homelab/perf_monitor.hpp`: Real `steady_clock` FPS / frame time, `/proc/self/statm` RSS RAM, and `getrusage` CPU time.
- `runtime/homelab/include/ps2sdk/homelab/homebrew_test_suite.hpp`: 11 real automated checks (`ELF Loading`, `R5900 Execution`, `Branch & Delay Slots`, `Memory Access`, `VU0`, `VU1`, `DMA`, `VIF/GIF`, `GS Rendering`, `SPU2 Audio`, `Controller Input`).

## Android Controls & Lifecycle
Open **Tools** in the top menu bar:
- **Homebrew Lab (ELF Runtime)**: Load active ELF, run (only enabled when `PT_LOAD` segments map cleanly), stop, or open preview.
- **Game Preview Window**: Displays real `640×448` RGBA32→ARGB_8888 output from `HomebrewSession`.
- **Run Homebrew Test Suite (11)**: Executes real assertions across all 11 subsystems.
- **Debug Console (Filtered)**: Filter by category (`ELF`, `RUNTIME`, `GPU`, `ERROR`, `TEST`), copy, or clear.
- **Real Performance Monitor**: Displays measured FPS (`0.0` if no frames run yet), RSS RAM, and CPU times.
- Hardware **keyboard / USB / Bluetooth gamepads** map to DualShock 2 bits via `onKeyDown` / `onKeyUp`.
- `onPause`, `onResume`, `onTrimMemory`, and `onDestroy` pause/stop execution safely.

## Known Limitations
- Full commercial PS2 games still depend on remaining unsupported R5900/COP2 macro ops, complete VU1 microprogram acceleration, and native Android AAudio/Oboe hardware audio output.
- Real-time Vulkan swapchain surface rendering for live Game Preview uses the CPU GS framebuffer preview path until the dedicated `VkSwapchainKHR` surface loop is finalized.
- Android APK / NDK ARM64 builds run via GitHub Actions CI.
