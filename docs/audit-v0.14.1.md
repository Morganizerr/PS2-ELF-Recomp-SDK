# v0.14.1 Engineering Audit

## Scope
This patch corrects a concrete control-flow graph modelling error found during direct source inspection of v0.14.0.

## Finding
`CfgBuilder::Build` previously added a post-delay-slot fallthrough successor only when a branch was neither unconditional nor a call. Since direct calls (`JAL`/`JALR`) are marked as calls, their caller continuation at `PC + 8` was omitted from the CFG. This made call blocks appear terminal after the delay slot, even though the caller resumes after the callee returns.

## Change
- Retain a continuation edge after the delay slot for call instructions.
- Preserve the direct target edge for direct calls.
- For indirect calls, retain the continuation edge despite the unknown callee target.
- Keep unconditional non-call jumps terminal and conditional branch fallthrough behavior unchanged.
- Add a regression test asserting both the direct callee edge and caller continuation edge for a JAL block.

## Verification
- ZIP integrity of input v0.14.0: PASS.
- Host Linux C++20 Release build, warnings-as-errors, tests disabled: PASS.
- `ps2recomp --version`: PASS (0.14.1 after version synchronization).
- GoogleTest suite: NOT RUN locally; dependency unavailable and network FetchContent did not complete.
- Android Gradle/NDK build: NOT RUN.
- Retail game boot/gameplay: NOT VERIFIED.

## Remaining major work
This is a CFG correctness patch, not completion of the PS2 recompilation pipeline. The decoder's `is_supported` flag indicates decode recognition and must not be interpreted as proof that the generated recompiler/runtime implements every opcode's semantics. VU0/VU1, EE/IOP services, GS, SPU2 and direct ARM64 lowering still require separate verification and implementation.
