#!/bin/sh
set -eu
out=build/android
src=platform/android
tools="$ANDROID_HOME/build-tools/36.0.0"
sdk="$ANDROID_HOME/platforms/android-36/android.jar"
export JAVA_HOME="${JAVA_HOME:-/opt/android-studio/jbr}"
export PATH="$JAVA_HOME/bin:$PATH"
key="$HOME/.android/sanopendreas-debug.keystore"
if [ ! -f "$key" ]; then
    mkdir -p "$HOME/.android"
    keytool -genkeypair -keystore "$key" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=SanOpendreas Debug"
fi
tmp=$(mktemp -d "$out/apk.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/classes" "$tmp/lib/arm64-v8a" "$tmp/assets"
javac --release 11 -cp "$sdk" -d "$tmp/classes" "$src"/*.java "$1"/android-project/app/src/main/java/org/libsdl/app/*.java
jar cf "$tmp/app.jar" -C "$tmp/classes" .
"$tools/d8" --min-api 24 --lib "$sdk" --output "$tmp" "$tmp/app.jar"
cp "$1/LICENSE.txt" "$tmp/assets/SDL2-LICENSE.txt"
cp "$2/LICENSE" "$tmp/assets/GL4ES-LICENSE.txt"
"$tools/aapt2" link -o "$tmp/base.apk" --manifest "$src/AndroidManifest.xml" -I "$sdk" -A "$tmp/assets"
for name in SDL2 GL main; do
    "$3/llvm-strip" --strip-unneeded "$out/runtime/libs/lib$name.so" -o "$tmp/lib/arm64-v8a/lib$name.so"
done
(cd "$tmp" && zip -q base.apk classes.dex lib/arm64-v8a/*.so)
"$tools/zipalign" -f 4 "$tmp/base.apk" "$tmp/aligned.apk"
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --out "$out/SanOpendreas.apk" "$tmp/aligned.apk"
"$tools/apksigner" verify "$out/SanOpendreas.apk"
