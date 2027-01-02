# PS2-ELF-Recomp-SDK v0.18.1

## EE INTC and COP0 external interrupt line

- HomebrewSession now maps EE INTC_STAT at `0x1000F000` and INTC_MASK at `0x1000F010`.
- INTC_STAT writes acknowledge pending bits (write-one-to-clear).
- INTC_MASK writes toggle selected mask bits (write-one-to-toggle).
- GraphicsBridge DMAC interrupt assertion raises INTC source bit 7.
- The enabled INTC pending state is reflected into COP0 Cause.IP2 (bit 10).
- Acknowledging or masking off the pending source clears the reflected Cause.IP2 line.

## Validation

- Clean host Release configure/build with GCC 14.2.0, Ninja, and warnings-as-errors.
- HomebrewSession header compiled with `-Wall -Wextra -Wpedantic -Werror`.
- Standalone end-to-end test passed: CH1 transfer completion -> DMAC D_STAT -> INTC_STAT -> COP0 Cause.IP2 -> INTC acknowledge.
- Standalone INTC mask toggle path passed.
- CLI reports `ps2recomp 0.18.1`.
- HMSTH BIN recompiled directly: BOOT2 `SLUS_202.51`, 4,089 functions, 363,064 translated instructions, 4,936 unsupported instructions.

## Limitations

This is an event-level interrupt line integration, not cycle-accurate interrupt scheduling. It does not implement full EE exception entry/interrupt acceptance, interrupt priority timing, all device sources, or BC0 condition semantics. HMSTH gameplay and Android APK execution are not verified.
