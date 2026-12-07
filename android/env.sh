# Wird von build.sh eingebunden: nutzt die projektlokale Toolchain (.toolchain/), falls vorhanden
# (angelegt durch `make android-init`). Ohne .toolchain/ bleibt die Umgebung unverändert
# (z.B. GitHub Actions oder ein bereits installiertes Android SDK).
_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -f "$_root/.toolchain/.ready" ]; then
    export HOME="$_root/.toolchain/home"
    export JAVA_HOME="$_root/.toolchain/jdk17"
    export ANDROID_HOME="$_root/.toolchain/android-sdk"
    export ANDROID_SDK_ROOT="$ANDROID_HOME"
    export ANDROID_NDK_HOME="$(ls -d "$ANDROID_HOME"/ndk/* | head -n1)"
    export PATH="$JAVA_HOME/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/cmdline-tools/latest/bin:$PATH"
fi
unset _root
