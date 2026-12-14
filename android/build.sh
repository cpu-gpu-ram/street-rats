#!/usr/bin/env bash
# Builds the Street Rats APK: raylib + the game's C++ as one native library inside a NativeActivity.
# No Gradle; one tiny Java class. Output: android/release/StreetRats-<version>.apk
#
# Needs: Android SDK (platforms;android-35, build-tools) + NDK, JDK (keytool), git.
#   ANDROID_HOME   default ~/Android/Sdk
#   ABIS           default "arm64-v8a armeabi-v7a x86_64"
#   KEYSTORE       default ~/.config/street-rats/release.keystore (created on first run, never committed)
set -euo pipefail
cd "$(dirname "$0")"

ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
NDK=${ANDROID_NDK:-$(ls -d "$ANDROID_HOME"/ndk/* | sort -V | tail -1)}
BT=${BUILD_TOOLS:-$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -1)}
JAR=$ANDROID_HOME/platforms/android-35/android.jar
API=24
ABIS=${ABIS:-"arm64-v8a armeabi-v7a x86_64"}
TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
GLUE=$NDK/sources/android/native_app_glue
RAYLIB=build/raylib
VERSION=$(sed -n 's/.*android:versionName="\([^"]*\)".*/\1/p' AndroidManifest.xml)
KEYDIR=$HOME/.config/street-rats
KEYSTORE=${KEYSTORE:-$KEYDIR/release.keystore}
PASSFILE=${PASSFILE:-$KEYDIR/keystore.pass}

for f in "$JAR" "$BT/aapt" "$BT/zipalign" "$BT/apksigner" "$BT/d8" "$GLUE/android_native_app_glue.c"; do
    [ -e "$f" ] || { echo "missing: $f" >&2; exit 1; }
done
[ -d $RAYLIB ] || git -c advice.detachedHead=false clone -q --depth 1 --branch 6.0 https://github.com/raysan5/raylib $RAYLIB

triple() {
    case $1 in
        arm64-v8a) echo aarch64-linux-android ;;
        armeabi-v7a) echo armv7a-linux-androideabi ;;
        x86_64) echo x86_64-linux-android ;;
        *) echo "unknown ABI $1" >&2; exit 1 ;;
    esac
}

rm -rf build/apk
mkdir -p build/apk release && cp -r ../assets build/apk/assets
for abi in $ABIS; do
    CC="$TC/$(triple "$abi")$API-clang"
    CXX="$TC/$(triple "$abi")$API-clang++"
    OUT=build/$abi
    mkdir -p "$OUT/obj"
    FLAGS="-O2 -fPIC -ffunction-sections -fdata-sections -DPLATFORM_ANDROID -DGRAPHICS_API_OPENGL_ES2 -I$RAYLIB/src -I$GLUE"
    if [ ! -f "$OUT/libraylib.a" ]; then
        echo "[$abi] raylib"
        for m in rcore rshapes rtextures rtext rmodels raudio; do
            "$CC" $FLAGS -std=gnu99 -w -c "$RAYLIB/src/$m.c" -o "$OUT/obj/rl_$m.o"
        done
        "$CC" $FLAGS -w -c "$GLUE/android_native_app_glue.c" -o "$OUT/obj/rl_glue.o"
        "$TC/llvm-ar" rcs "$OUT/libraylib.a" "$OUT"/obj/rl_*.o
    fi
    echo "[$abi] game"
    pids=()  # at most 4 compilers at once: keeps a laptop cool
    for src in ../src/*.cpp; do
        "$CXX" ${FLAGS/-I$RAYLIB\/src/-isystem $RAYLIB/src} -std=c++17 -Wall -Wextra -c "$src" -o "$OUT/obj/game_$(basename "$src" .cpp).o" &
        pids+=($!)
        if [ ${#pids[@]} -ge 4 ]; then
            wait "${pids[0]}" || { echo "[$abi] compile failed" >&2; exit 1; }
            pids=("${pids[@]:1}")
        fi
    done
    for p in "${pids[@]}"; do wait "$p" || { echo "[$abi] compile failed" >&2; exit 1; }; done
    mkdir -p "build/apk/lib/$abi"
    # --wrap=fopen lets raylib read files from inside the APK (fonts); see raylib rcore_android.c
    "$CXX" -shared -o "build/apk/lib/$abi/libmain.so" "$OUT"/obj/game_*.o "$OUT/libraylib.a" \
        -u ANativeActivity_onCreate -Wl,--wrap=fopen -Wl,--gc-sections -Wl,--no-undefined -Wl,-z,max-page-size=16384 \
        -static-libstdc++ -llog -landroid -lEGL -lGLESv2 -lOpenSLES -lm -ldl
    "$TC/llvm-strip" --strip-unneeded "build/apk/lib/$abi/libmain.so"
done

echo "[java] fullscreen activity"
# One small Java class (MainActivity) hides the system bars; everything else is native.
rm -rf build/java build/dex && mkdir -p build/java build/dex
javac -nowarn --release 11 -classpath "$JAR" -d build/java $(find java -name "*.java")
"$BT/d8" --release --min-api 24 --lib "$JAR" --output build/dex $(find build/java -name "*.class")

echo "[apk] package"
# assets were copied in whole above
cp build/dex/classes.dex build/apk/classes.dex
"$BT/aapt" package -f -M AndroidManifest.xml -S res -A build/apk/assets -I "$JAR" -F build/unsigned.apk
(cd build/apk && find lib -name "*.so" -print0 | xargs -0 "$BT/aapt" add ../unsigned.apk >/dev/null)
(cd build/apk && "$BT/aapt" add ../unsigned.apk classes.dex >/dev/null)
"$BT/zipalign" -f -p 4 build/unsigned.apk build/aligned.apk

if [ ! -f "$KEYSTORE" ]; then
    echo "[apk] creating signing key at $KEYSTORE (back it up: updates must be signed with the same key)"
    mkdir -p "$KEYDIR" && chmod 700 "$KEYDIR"
    [ -f "$PASSFILE" ] || { head -c 24 /dev/urandom | base64 | tr -d '/+=' > "$PASSFILE"; chmod 600 "$PASSFILE"; }
    keytool -genkeypair -keystore "$KEYSTORE" -storepass:file "$PASSFILE" -keypass:file "$PASSFILE" -alias streetrats \
        -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Street Rats" >/dev/null 2>&1
    chmod 600 "$KEYSTORE"
fi
APK=release/StreetRats-$VERSION.apk
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass "file:$PASSFILE" --ks-key-alias streetrats --out "$APK" build/aligned.apk
rm -f "$APK.idsig"
"$BT/apksigner" verify "$APK"
sha256sum "$APK" | tee "$APK.sha256"
ls -la "$APK"
