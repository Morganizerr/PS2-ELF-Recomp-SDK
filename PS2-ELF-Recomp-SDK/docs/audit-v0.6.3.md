# v0.6.3 patch audit

This release addresses misleading status and generated-project integration; it does not claim full PS2 game compatibility.

## Changes
- Android status remains `REVIEW REQUIRED` when the recompiler reports unsupported instructions. A zero count is required for the UI's clean-ready state.
- Disassembly annotates instructions the decoder marks unsupported, with the decoder's reason.
- Project generator metadata now records SDK 0.6.3.
- Generated project CMake requires `PS2SDK_ROOT`, adds the SDK as a subdirectory with CLI/tests disabled, and links the generated game target to `ps2sdk_ee` and `ps2sdk_common`.

## Scope / limitations
- The unsupported count is not automatically a bug: it reflects instructions not currently handled by decoder/code generation.
- This patch does not implement the missing R5900/MMI/COP2/VU instruction set.
- It does not implement a complete GS Vulkan renderer, IOP/BIOS compatibility, or full game boot path.
- Android APK/device validation must still be performed by CI and on target hardware.
