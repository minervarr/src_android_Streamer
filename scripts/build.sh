#!/usr/bin/env bash
# Build the Streamer Android APK from THIS platform repository.
# Output: app/build/outputs/apk/debug/app-<abi>-debug.apk
#
# Needs JDK 17+, Android SDK (compileSdk 37, NDK 29.0.14206865) and slangc.
# Nothing is installed on any device.
set -euo pipefail
cd "$(dirname "$0")/.."

export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
    for d in "$ANDROID_HOME/ndk/29.0.14206865" "$ANDROID_HOME/ndk/30.0.16248370"; do
        [[ -d "$d" ]] && { export ANDROID_NDK_HOME="$d"; break; }
    done
fi

slangc="${VCE_SLANGC:-/opt/shader-slang/bin/slangc}"
if [[ ! -x "$slangc" ]]; then
    slangc="$(command -v slangc || true)"
fi
if [[ -z "$slangc" || ! -x "$slangc" ]]; then
    echo "error: slangc not found (set VCE_SLANGC)" >&2
    exit 2
fi

bash ./gradlew :app:assembleDebug -Pvce.slangc="$slangc" --console=plain "$@"
echo "Built APKs under app/build/outputs/apk/debug/"
