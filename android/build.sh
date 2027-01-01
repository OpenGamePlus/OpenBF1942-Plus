#!/bin/bash
# Builds build-android/openbf1942.apk (arm64). Needs the Android SDK (platform 34, build-tools 35, an NDK) and a JDK.
# OBF_VERSION=v1.2.3: a release. OBF_KEYSTORE=file with OBF_KEY_PASS=its password: signed with that key, else with one
# made here for trials. A phone updates an app only to one signed with the same key.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${ANDROID_HOME:-$HOME/Android/Sdk} out=build-android
ndk=$(ls -d "$sdk"/ndk/* | sort -V | tail -1) tools=$sdk/build-tools/35.0.0 jar=$sdk/platforms/android-34/android.jar
version=${OBF_VERSION:-} code=1
if [[ $version =~ ^v([0-9]+)\.([0-9]+)\.([0-9]+)$ ]]; then code=$((BASH_REMATCH[1] * 10000 + BASH_REMATCH[2] * 100 + BASH_REMATCH[3])); fi
cmake -S . -B $out -G Ninja -DOBF_VERSION="$version" -DCMAKE_BUILD_TYPE=Release -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DANDROID_STL=c++_static -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake"
cmake --build $out --target obf_mapview SDL2
rm -rf $out/apk && mkdir -p $out/apk/{classes,dex,gen,lib/arm64-v8a,assets/licenses}
cp LICENSE $out/apk/assets/LICENSE.txt
cp $out/_deps/sdl2-src/LICENSE.txt $out/apk/assets/licenses/SDL2.txt
cp $out/_deps/joltphysics-src/LICENSE $out/apk/assets/licenses/JoltPhysics.txt
cp $out/libmain.so "$(find $out/_deps/sdl2-build -name 'libSDL2*.so' | head -1)" $out/apk/lib/arm64-v8a/
[ -e $out/apk/lib/arm64-v8a/libSDL2.so ] || mv $out/apk/lib/arm64-v8a/libSDL2*.so $out/apk/lib/arm64-v8a/libSDL2.so
"$ndk"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip $out/apk/lib/arm64-v8a/*.so
"$tools"/aapt2 compile --dir android/res -o $out/apk/res.zip
"$tools"/aapt2 link -o $out/apk/raw.apk -I "$jar" --manifest android/AndroidManifest.xml -A $out/apk/assets \
  --version-code $code --version-name "${version:-trial}" --java $out/apk/gen $out/apk/res.zip
javac -nowarn -source 8 -target 8 -cp "$jar" -d $out/apk/classes $(find android/src $out/apk/gen $out/_deps/sdl2-src/android-project/app/src/main/java -name '*.java') 2>&1 | grep -v -i '^note\|warning' || true
"$tools"/d8 --release --min-api 26 --lib "$jar" --output $out/apk/dex $(find $out/apk/classes -name '*.class')
(cd $out/apk && zip -q -j raw.apk dex/classes.dex && zip -q -r raw.apk lib)
"$tools"/zipalign -f -p 4 $out/apk/raw.apk $out/apk/aligned.apk
if [ -z "${OBF_KEYSTORE:-}" ]; then
  export OBF_KEYSTORE=$out/debug.keystore OBF_KEY_PASS=android
  [ -e $OBF_KEYSTORE ] || keytool -genkeypair -keystore $OBF_KEYSTORE -storepass android -keypass android -alias debug -dname CN=debug -keyalg RSA -validity 10000
fi
"$tools"/apksigner sign --ks "$OBF_KEYSTORE" --ks-pass env:OBF_KEY_PASS --out $out/openbf1942.apk $out/apk/aligned.apk
ls -l $out/openbf1942.apk
