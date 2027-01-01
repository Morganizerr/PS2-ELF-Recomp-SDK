# Termux build and GitHub workflow

## 1. Install prerequisites

```bash
pkg update && pkg upgrade
pkg install git clang cmake ninja make zip unzip
```

## 2. Build the SDK CLI on the phone

From the repository root:

```bash
bash scripts/build-termux.sh
```

This builds the host CLI for Termux. It does **not** build the Android APK.

## 3. Push changes to GitHub

```bash
git add -A
git status
git commit -m "Update PS2 ELF Recomp SDK"
git push
```

If the branch has no upstream yet:

```bash
git push --set-upstream origin main
```

## 4. Build the Android APK with GitHub Actions

Push to `main` or `master`. The `Android ARM64 Build` workflow installs JDK 17, Android SDK, NDK 26.3 and Gradle 8.7, then builds the `arm64-v8a` debug APK. Download the artifact named `ps2sdk-android-arm64-debug-apk` from the completed Actions run.

The `Tests` workflow runs the GoogleTest suite on Ubuntu. The `Linux Build` workflow builds GCC and Clang CLI targets.

## 5. Install the APK

After downloading the APK, open it from Android Downloads / your file manager and approve installation from that source. Termux is not required to install the APK. If you have ADB access from another device, use `adb install -r app-debug.apk`.

## 6. Report results

For failures, attach the complete GitHub Actions log and the app's Homebrew Lab report. Do not share copyrighted game images or game data; the diagnostic report and your own legally obtained test image are sufficient.

## 7. Replace an existing checkout from the SDK ZIP (if needed)

```bash
cd ~/PS2-ELF-Recomp-SDK
rm -rf ~/ps2sdk_tmp
mkdir -p ~/ps2sdk_tmp
unzip -o ~/storage/downloads/PS2-ELF-Recomp-SDK-v0.15.9.zip -d ~/ps2sdk_tmp
cp -rf ~/ps2sdk_tmp/PS2-ELF-Recomp-SDK-v0.15.9/. .
rm -rf ~/ps2sdk_tmp
```

Then commit and push using section 3. The directory name inside the ZIP matches the archive version.
