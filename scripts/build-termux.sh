#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${ROOT}/build/termux-release"

if ! command -v cmake >/dev/null 2>&1 || ! command -v ninja >/dev/null 2>&1 || ! command -v clang++ >/dev/null 2>&1; then
  echo "Missing build tools. Install with: pkg install cmake ninja clang git make"
  exit 2
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DPS2SDK_BUILD_CLI=ON \
  -DPS2SDK_BUILD_TESTS=OFF \
  -DPS2SDK_WARNINGS_AS_ERRORS=ON
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

CLI="$BUILD_DIR/compiler/cli"
"$CLI/ps2sdk" --version
"$CLI/ps2recomp" --version
"$CLI/ps2recomp" --help >/dev/null

echo
echo "Termux host build passed. Build directory: $BUILD_DIR"
echo "Note: this builds SDK CLI tools for Termux, not the Android APK."
