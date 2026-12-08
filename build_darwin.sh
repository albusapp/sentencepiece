#!/bin/bash
# Builds SentencePiece Lite for iOS devices, the iOS Simulator and macOS, and packages
# the three builds into libsentencepiece_lite.xcframework.
set -euo pipefail
cd "$(dirname "$0")"

out="$PWD/build_darwin"
include="$out/include"
xcframework_args=()

mkdir -p "$include"
cp lite/sentencepiece_lite.h lite/cached_sentencepiece_lite.h "$include/"
cat > "$include/module.modulemap" <<'EOF'
module libsentencepiece_lite {
  header "sentencepiece_lite.h"
  header "cached_sentencepiece_lite.h"
  export *
  requires cplusplus
}
EOF

# Builds both lite static libraries in $out/<name>, passing any further arguments to
# CMake, and merges them into one archive for the xcframework.
build_slice() {
  local build="$out/$1"; shift
  cmake -S lite -B "$build" -DSPM_LITE_ENABLE_ABSL=OFF -DSPM_LITE_ENABLE_UTF8_RANGE=OFF "$@"
  cmake --build "$build" --target sentencepiece_lite cached_sentencepiece_lite --parallel
  mkdir -p "$build/merged"
  libtool -static -o "$build/merged/libsentencepiece_lite.a" "$build/libsentencepiece_lite.a" "$build/libcached_sentencepiece_lite.a"
  xcframework_args+=(-library "$build/merged/libsentencepiece_lite.a" -headers "$include")
}

# The macOS build is native, so the flatc it builds runs here and serves the iOS cross builds.
build_slice macos -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.5
for platform in OS64 SIMULATORARM64; do
  build_slice "$platform" -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/ios.toolchain.cmake" \
    -DPLATFORM="$platform" -DDEPLOYMENT_TARGET=18.6 -DENABLE_BITCODE=OFF \
    -DSPM_FLATC_EXECUTABLE="$out/macos/_deps/flatbuffers-build/flatc"
done

rm -rf libsentencepiece_lite.xcframework
xcodebuild -create-xcframework "${xcframework_args[@]}" -output libsentencepiece_lite.xcframework
