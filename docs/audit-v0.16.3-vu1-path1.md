# v0.16.3 VU1 / GIF PATH1 integration verification

## Scope

This release adds an automated integration regression for the existing VU1 XGKICK callback path. It verifies that a GIF packet uploaded into VU1 data memory is forwarded by `Vu1Runtime::TriggerXgkick`, consumed by `GraphicsBridge`, decoded by the GIF packet decoder, and applied to the GS software framebuffer.

A second regression verifies the VIF1 MPG + MSCAL path: a microprogram uploaded from EE RAM through the VIF1 decoder is executed by the VU1 core and updates VF3 as expected.

## Verified host smoke test

A standalone C++20 integration smoke test was compiled with `-Wall -Wextra -Wpedantic -Werror` against the SDK's built EE, VU0, VU1, MIPS decoder, and common static libraries.

- VU1 data upload + XGKICK callback: PASS.
- GIF tag decoding and A+D writes: PASS (4 writes including the PRE/PRIM write).
- GS sprite rasterization and framebuffer pixel check: PASS.
- VIF1 MPG upload + MSCAL execution: PASS.
- VU1 VADD result VF3 = (11, 22, 33, 44): PASS.

## Boundaries

This does not establish full VU1 ISA coverage, cycle-accurate VU1 behavior, complete VIF1 unpack semantics, complete GS hardware behavior, or a Vulkan renderer. It verifies the existing SDK path end-to-end for the tested packet and microprogram cases. Android NDK/APK build and device execution are not verified here.
