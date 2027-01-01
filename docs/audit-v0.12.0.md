# v0.12.0 Engineering Audit

## Scope

- Audited the current SDK archive and six external PS2/recompilation/reverse-engineering reference archives supplied for this update.
- Implemented a new Android native project ZIP export path in the app.
- Added a self-contained Android/NDK/CMake export template containing only the SDK's existing source subset and original scaffolding files.
- Updated SDK/app/project metadata to v0.12.0.

## Verification

| Check | Result |
|---|---|
| SDK host Release build, GCC 14.2, warnings-as-errors, tests disabled | PASS |
| Export template host CMake configure | PASS with synthetic generated-region files |
| Export template host compile/link | PASS; `ps2nativeport_host` ran and printed metadata |
| GoogleTest test-enabled configure | BLOCKED: dependency download did not complete in environment |
| Android Gradle/NDK build | NOT RUN: Android SDK/NDK and Gradle unavailable in environment |
| Retail HMSTH boot/gameplay | NOT RUN |

## Release boundary

v0.12.0 adds the ZIP exporter and makes the generated project self-contained for its included source subset. It does not complete the PS2 hardware runtime or prove a retail game port. Read `implementation-status.md`, `reference-audit-v0.12.0.md`, and `native-port-export.md` before using the generated project as a game build.
