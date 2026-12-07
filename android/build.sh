#!/usr/bin/env bash
# Baut panoptycus.apk (Android) aus diesem Repository.
#
# Voraussetzungen: git, JDK 17, Android SDK + NDK (ANDROID_HOME) - lokal einrichten mit `make android-init`
# (legt alles in .toolchain/ ab, wird hier automatisch verwendet). In GitHub Actions
# (ubuntu-latest) ist alles vorhanden - siehe .github/workflows/android.yml.
#
#   ./android/build.sh              -> android/build/panoptycus.apk
#   BUILD_TYPE=Debug ./android/build.sh
#
# Optional: SDL_DIR / SDL_IMAGE_DIR auf bereits vorhandene Quellen zeigen lassen
# (sonst werden SDL2 release-2.32.x und SDL2_image release-2.8.x von GitHub geladen).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# projektlokale Toolchain (make android-init), falls vorhanden
source "$ROOT/android/env.sh"
WORK="${WORK:-$ROOT/android/build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
PROJECT="$WORK/project"
JNI="$PROJECT/app/jni"
ASSETS="$PROJECT/app/src/main/assets"

mkdir -p "$WORK"

# ---- SDL2 + SDL2_image ----
fetch() { # name url ref dir
    if [ -n "${!4:-}" ]; then echo "$1: nutze ${!4}"; return; fi
    local d="$WORK/$1"
    [ -d "$d/.git" ] || git clone --depth 1 --branch "$3" "$2" "$d"
    printf -v "$4" '%s' "$d"
}
SDL_DIR="${SDL_DIR:-}"; SDL_IMAGE_DIR="${SDL_IMAGE_DIR:-}"
fetch SDL2       https://github.com/libsdl-org/SDL.git       release-2.32.x SDL_DIR
fetch SDL2_image https://github.com/libsdl-org/SDL_image.git release-2.8.x  SDL_IMAGE_DIR

# ---- Gradle-Projekt aus der SDL-Vorlage ----
rm -rf "$PROJECT"
cp -r "$SDL_DIR/android-project" "$PROJECT"
rm -rf "$JNI/src" "$PROJECT/app/jni/CMakeLists.txt"
mkdir -p "$JNI/SDL" "$JNI/SDL2_image" "$JNI/src"
(cd "$SDL_DIR"       && tar --exclude=.git -cf - .) | (cd "$JNI/SDL"       && tar xf -)
(cd "$SDL_IMAGE_DIR" && tar --exclude=.git -cf - .) | (cd "$JNI/SDL2_image" && tar xf -)

# unsere Dateien über die Vorlage legen (build.gradle, Manifest, Application.mk, Android.mk, Texte)
cp -r "$ROOT/android/template/." "$PROJECT/"

# ---- Spiel-Quellen ----
cp "$ROOT"/*.c "$ROOT"/*.h "$ROOT"/*.inc "$JNI/src/"

# ---- Daten: assets/ und data/ landen im APK-Ordner assets/ (gleiche relative Pfade wie am Desktop) ----
rm -rf "$ASSETS"
mkdir -p "$ASSETS/assets" "$ASSETS/data"
cp -r "$ROOT/assets/." "$ASSETS/assets/"
find "$ASSETS/assets/map" -name '*Top.png' -delete          # Overlay-Ebenen: derzeit ohne Inhalt, unter Android ungenutzt
for f in maps.dat monsters.dat strength.dat tiers.dat panoptycus.default.conf; do cp "$ROOT/data/$f" "$ASSETS/data/"; done

# ---- Debug-Schlüssel sicherstellen (zum Signieren) ----
KS="$HOME/.android/debug.keystore"
if [ ! -f "$KS" ]; then
    mkdir -p "$HOME/.android"
    keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
fi

[ "${SKIP_GRADLE:-0}" = 1 ] && { echo "Projekt liegt in $PROJECT (SKIP_GRADLE=1)"; exit 0; }

# ---- bauen ----
cd "$PROJECT"
chmod +x gradlew
./gradlew --no-daemon "assemble$BUILD_TYPE"
lower="$(echo "$BUILD_TYPE" | tr 'A-Z' 'a-z')"
cp "app/build/outputs/apk/$lower/app-$lower.apk" "$WORK/panoptycus.apk"
echo "Fertig: $WORK/panoptycus.apk"
