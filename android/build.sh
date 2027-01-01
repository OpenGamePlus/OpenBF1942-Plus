#!/bin/bash
# Builds build-android/openbf1942.apk (arm64, debug key). Needs the Android SDK (platform 34, build-tools 35, an NDK) and a JDK.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${ANDROID_HOME:-$HOME/Android/Sdk} out=build-android
ndk=$(ls -d "$sdk"/ndk/* | sort -V | tail -1) tools=$sdk/build-tools/35.0.0 jar=$sdk/platforms/android-34/android.jar
cmake -S . -B $out -G Ninja -DCMAKE_BUILD_TYPE=Release -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DANDROID_STL=c++_static -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake"
cmake --build $out --target obf_mapview SDL2
rm -rf $out/apk && mkdir -p $out/apk/{classes,dex,gen,lib/arm64-v8a}
cp $out/libmain.so "$(find $out/_deps/sdl2-build -name 'libSDL2*.so' | head -1)" $out/apk/lib/arm64-v8a/
[ -e $out/apk/lib/arm64-v8a/libSDL2.so ] || mv $out/apk/lib/arm64-v8a/libSDL2*.so $out/apk/lib/arm64-v8a/libSDL2.so
"$ndk"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip $out/apk/lib/arm64-v8a/*.so
"$tools"/aapt2 compile --dir android/res -o $out/apk/res.zip
"$tools"/aapt2 link -o $out/apk/raw.apk -I "$jar" --manifest android/AndroidManifest.xml --java $out/apk/gen $out/apk/res.zip
javac -nowarn -source 8 -target 8 -cp "$jar" -d $out/apk/classes $(find android/src $out/apk/gen $out/_deps/sdl2-src/android-project/app/src/main/java -name '*.java') 2>&1 | grep -v -i '^note\|warning' || true
"$tools"/d8 --release --min-api 26 --lib "$jar" --output $out/apk/dex $(find $out/apk/classes -name '*.class')
(cd $out/apk && zip -q -j raw.apk dex/classes.dex && zip -q -r raw.apk lib)
"$tools"/zipalign -f -p 4 $out/apk/raw.apk $out/apk/aligned.apk
key=$out/debug.keystore
[ -e $key ] || keytool -genkeypair -keystore $key -storepass android -keypass android -alias debug -dname CN=debug -keyalg RSA -validity 10000
"$tools"/apksigner sign --ks $key --ks-pass pass:android --out $out/openbf1942.apk $out/apk/aligned.apk
ls -l $out/openbf1942.apk
