#!/usr/bin/env bash
# Richtet die Android-Toolchain projektlokal in .toolchain/ ein (JDK 17, Android SDK, NDK).
# Aufruf: make android-init   (oder direkt ./android/init.sh). Mehrfaches Ausführen ist unkritisch:
# bereits vorhandene Teile werden übersprungen.
set -euo pipefail
cd "$(dirname "$0")/.."
T="$(pwd)/.toolchain"
JDK="$T/jdk17"; SDK="$T/android-sdk"
CMDTOOLS_URL="${CMDTOOLS_URL:-https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip}"
NDK_VERSION="${NDK_VERSION:-26.1.10909125}"

for c in curl tar unzip; do command -v "$c" >/dev/null || { echo "Fehlt: $c" >&2; exit 1; }; done
mkdir -p "$JDK" "$SDK/cmdline-tools" "$T/home" "$T/dl"

# 1. JDK 17 (Temurin)
if [ ! -x "$JDK/bin/java" ]; then
    case "$(uname -m)" in aarch64|arm64) arch=aarch64 ;; *) arch=x64 ;; esac
    curl -fL "https://api.adoptium.net/v3/binary/latest/17/ga/linux/$arch/jdk/hotspot/normal/eclipse?project=jdk" -o "$T/dl/jdk17.tar.gz"
    tar -xzf "$T/dl/jdk17.tar.gz" -C "$JDK" --strip-components=1
fi

# 2. Android Command-Line Tools
if [ ! -x "$SDK/cmdline-tools/latest/bin/sdkmanager" ]; then
    curl -fL "$CMDTOOLS_URL" -o "$T/dl/cmdtools.zip"
    rm -rf "$SDK/cmdline-tools/latest" "$SDK/cmdline-tools/cmdline-tools"
    unzip -q "$T/dl/cmdtools.zip" -d "$SDK/cmdline-tools"
    mv "$SDK/cmdline-tools/cmdline-tools" "$SDK/cmdline-tools/latest"
fi

# 3. SDK-Pakete und NDK
export JAVA_HOME="$JDK"
export PATH="$JAVA_HOME/bin:$PATH"
SDKMANAGER="$SDK/cmdline-tools/latest/bin/sdkmanager"
yes | "$SDKMANAGER" --sdk_root="$SDK" --licenses >/dev/null || true
"$SDKMANAGER" --sdk_root="$SDK" \
    "platform-tools" \
    "platforms;android-34" "platforms;android-35" \
    "build-tools;34.0.0" "build-tools;35.0.0" \
    "ndk;$NDK_VERSION"

rm -rf "$T/dl"
touch "$T/.ready"
echo "Android-Toolchain bereit: $T"
