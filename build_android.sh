#!/bin/bash
# Builds SentencePiece Lite and its JNI wrapper (android/) into one libsentencepiecejni.so per Android ABI,
# in build_android/jniLibs/<abi>/, ready to drop into an app's src/main/jniLibs.
set -euo pipefail
cd "$(dirname "$0")"

sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
ndk="${ANDROID_NDK:-$sdk/ndk/29.0.14206865}"
command -v cmake >/dev/null || PATH="$sdk/cmake/3.22.1/bin:$PATH"
command -v ninja >/dev/null || PATH="$sdk/cmake/3.22.1/bin:$PATH"

out="$PWD/build_android"
host="$out/host"
dist="$out/dist"

# The host build generates the FlatBuffers header needed by the amalgamation, and builds spm_to_fb to convert
# a .model into the .spm.fb loaded at runtime.
cmake -S lite -B "$host" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSPM_LITE_ENABLE_ABSL=OFF -DSPM_LITE_ENABLE_UTF8_RANGE=OFF
cmake --build "$host" --target generate_sentencepiece_lite_fbs spm_to_fb
python3 lite/amalgamate.py --build_dir "$host" --output_dir "$dist"

for abi in arm64-v8a armeabi-v7a x86 x86_64; do
  build="$out/$abi"
  cmake -S android -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static \
    -DSPM_LITE_DIST="$dist"
  cmake --build "$build"
  mkdir -p "$out/jniLibs/$abi"
  "$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-strip" --strip-unneeded \
    -o "$out/jniLibs/$abi/libsentencepiecejni.so" "$build/libsentencepiecejni.so"
done
