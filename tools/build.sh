#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.."; pwd)
ndk=$(realpath "$1")
preloader_lib=$(realpath "$2")
levi_headers=$(realpath "$3")
out=$(realpath -m "$4")

mkdir -p "$out"

llvm="$ndk/toolchains/llvm/prebuilt/linux-x86_64"

cd "$root"

"$llvm/bin/clang++" --target=aarch64-linux-android28 \
    --sysroot="$llvm/sysroot" \
    -std=c++20 -O2 -fPIC -shared \
    -fvisibility=hidden -fvisibility-inlines-hidden \
    -Wall -Wextra -Wpedantic \
    -DANDROID -D__ANDROID__ \
    -DMCNAPI= -DMCAPI= -DLL_API= \
    -Isrc -Isdk \
    -I"$levi_headers/src/common/common" \
    -I"$levi_headers/src/client/common" \
    src/native.cpp \
    src/lyrics_renderer.cpp \
    src/sky_renderer.cpp \
    src/camera.cpp \
    src/world_scope.cpp \
    src/storage.cpp \
    src/controller.cpp \
    src/text_layout.cpp \
    src/occlusion.cpp \
    src/panel.cpp \
    src/font_atlas.cpp \
    src/button_icons.cpp \
    -L"$root/sdk" \
    -lpreloader \
    -llog -ldl -landroid -lEGL -lGLESv3 \
    -Wl,--no-undefined \
    -Wl,-z,nodelete \
    -Wl,-soname,libskylyrics.so \
    -o "$out/libskylyrics.so"

python3 tools/package.py "$out/libskylyrics.so" "$out"

echo "Build complete: $out/libskylyrics.so"
echo "Package: $out/skylyrics.levipack"