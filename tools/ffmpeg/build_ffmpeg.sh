#!/usr/bin/env bash
# Cross-build the MTBStudioX media tools (ffmpeg.exe, ffprobe.exe) for Windows
# x64: CPU codecs, AMD AMF and Intel Quick Sync, with no NVIDIA/CUDA code.
# Host: Ubuntu 24.04 (or WSL) with mingw-w64, cmake, nasm, make, pkg-config, git, zip.
#
#   build_ffmpeg.sh [--sources DIR] [--work DIR] [--out DIR] [--offline]
#
# Every source is checked against a pinned commit. --offline never clones.
set -euo pipefail
NAME=mtbstudiox-ffmpeg-9.1-amf-cpu-win64
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=/tmp/mtb-ffmpeg; SRC=; OUT=$PWD; OFFLINE=0
while [ $# -gt 0 ]; do case $1 in
  --sources) SRC=$2; shift 2;; --work) WORK=$2; shift 2;;
  --out) OUT=$2; shift 2;; --offline) OFFLINE=1; shift;;
  *) echo "unknown option $1" >&2; exit 2;; esac; done
SRC=${SRC:-$WORK/src}; P=$WORK/prefix; B=$WORK/build; J=${JOBS:-$(nproc)}
mkdir -p "$SRC" "$OUT"; OUT=$(cd "$OUT" && pwd); rm -rf "$P" "$B"; mkdir -p "$P/lib/pkgconfig" "$P/include" "$B"

H=x86_64-w64-mingw32
for t in $H-gcc-posix $H-g++-posix cmake nasm make pkg-config git zip; do
  command -v "$t" >/dev/null || { echo "missing tool: $t" >&2; exit 2; }
done

# name url ref commit
SOURCES=$(cat "$HERE/sources.lock")
while read -r name url ref commit; do
  [ -z "${name:-}" ] && continue; case $name in \#*) continue;; esac
  if [ ! -d "$SRC/$name/.git" ]; then
    [ $OFFLINE = 1 ] && { echo "offline: missing source $SRC/$name" >&2; exit 1; }
    # Fetch the pinned commit itself: a branch such as x264 "stable" moves.
    git init -q "$SRC/$name"
    git -C "$SRC/$name" remote add origin "$url"
    filter=
    # The AMF repository carries over 1 GB of samples; only its headers are built.
    if [ "$name" = amf ]; then filter=--filter=blob:none; git -C "$SRC/$name" sparse-checkout set amf/public/include; fi
    git -C "$SRC/$name" fetch -q --depth 1 $filter origin "$commit"
    git -c advice.detachedHead=false -C "$SRC/$name" checkout -q "$commit"
  fi
  got=$(git -C "$SRC/$name" rev-parse HEAD)
  [ "$got" = "$commit" ] || { echo "$name: expected $commit, found $got" >&2; exit 1; }
  [ -z "$(git -C "$SRC/$name" status --porcelain --untracked-files=no)" ] || { echo "$name: modified source tree" >&2; exit 1; }
done <<<"$SOURCES"
# Build in copies so the checked sources stay untouched.
for n in zlib x264 x265 aom amf libvpl ffmpeg; do cp -a "$SRC/$n" "$B/$n"; done

cat > "$B/toolchain.cmake" <<TC
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $H-gcc-posix)
set(CMAKE_CXX_COMPILER $H-g++-posix)
set(CMAKE_RC_COMPILER $H-windres)
set(CMAKE_ASM_NASM_COMPILER nasm)
set(CMAKE_FIND_ROOT_PATH /usr/$H)
TC

echo "== zlib"
make -C "$B/zlib" -f win32/Makefile.gcc -j"$J" PREFIX=$H- libz.a
cp "$B/zlib/libz.a" "$P/lib/"; cp "$B/zlib/zlib.h" "$B/zlib/zconf.h" "$P/include/"
cat > "$P/lib/pkgconfig/zlib.pc" <<PC
Name: zlib
Description: zlib
Version: 1.3.1
Libs: -L$P/lib -lz
Cflags: -I$P/include
PC

echo "== x264"
( cd "$B/x264" && CC=$H-gcc-posix ./configure --host=$H --cross-prefix=$H- --prefix="$P" \
    --enable-static --disable-cli --disable-opencl && make -j"$J" && make install )

echo "== x265 (8-bit and 10-bit; HDR export needs 10-bit)"
x265_common=(-DCMAKE_TOOLCHAIN_FILE="$B/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release
             -DENABLE_SHARED=OFF -DENABLE_CLI=OFF)
cmake -S "$B/x265/source" -B "$B/x265-10" "${x265_common[@]}" -DHIGH_BIT_DEPTH=ON -DEXPORT_C_API=OFF
cmake --build "$B/x265-10" -j"$J"
mkdir -p "$B/x265-8"; cp "$B/x265-10/libx265.a" "$B/x265-8/libx265_main10.a"
cmake -S "$B/x265/source" -B "$B/x265-8" "${x265_common[@]}" -DCMAKE_INSTALL_PREFIX="$P" \
  -DEXTRA_LIB=x265_main10.a -DEXTRA_LINK_FLAGS=-L. -DLINKED_10BIT=ON
cmake --build "$B/x265-8" -j"$J"
cmake --install "$B/x265-8"
( cd "$B/x265-8" && mv libx265.a libx265_main.a && $H-ar -M <<MRI
CREATE libx265.a
ADDLIB libx265_main.a
ADDLIB libx265_main10.a
SAVE
END
MRI
  cp libx265.a "$P/lib/libx265.a" )
# Static link order: drop the shared libgcc and give the C++ runtime explicitly.
sed -i 's/-lgcc_s//g; s/^Libs.private:.*/Libs.private: -lstdc++ -lm -lgcc -lwinpthread/' "$P/lib/pkgconfig/x265.pc"

echo "== libaom"
cmake -S "$B/aom" -B "$B/aom-build" -DCMAKE_TOOLCHAIN_FILE="$B/toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DAOM_TARGET_CPU=x86_64 -DBUILD_SHARED_LIBS=OFF \
  -DENABLE_DOCS=0 -DENABLE_TESTS=0 -DENABLE_EXAMPLES=0 -DENABLE_TOOLS=0 -DCONFIG_AV1_HIGHBITDEPTH=1
cmake --build "$B/aom-build" -j"$J"
cmake --install "$B/aom-build"

echo "== libvpl (keeps the app's Intel Quick Sync option working)"
cmake -S "$B/libvpl" -B "$B/libvpl-build" -DCMAKE_TOOLCHAIN_FILE="$B/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$P" -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF -DINSTALL_EXAMPLES=OFF
cmake --build "$B/libvpl-build" -j"$J"
cmake --install "$B/libvpl-build"
sed -i 's/^Libs.private:.*/Libs.private: -lstdc++/' "$P/lib/pkgconfig/vpl.pc"

echo "== AMF headers"
mkdir -p "$P/include/AMF"; cp -r "$B/amf/amf/public/include/." "$P/include/AMF/"

echo "== FFmpeg"
( cd "$B/ffmpeg"
  export PKG_CONFIG_LIBDIR="$P/lib/pkgconfig"
  ./configure --arch=x86_64 --target-os=mingw32 --cross-prefix=$H- --cc=$H-gcc-posix --cxx=$H-g++-posix \
    --pkg-config=pkg-config --pkg-config-flags=--static --prefix="$P" \
    --enable-gpl --enable-version3 --enable-static --disable-shared --disable-autodetect \
    --disable-doc --disable-debug --disable-ffplay --disable-network --enable-w32threads \
    --enable-zlib --enable-libx264 --enable-libx265 --enable-libaom \
    --enable-amf --enable-libvpl --enable-d3d11va --enable-dxva2 --enable-mediafoundation \
    --disable-cuda --disable-cuda-llvm --disable-cuvid --disable-ffnvcodec --disable-nvdec --disable-nvenc --disable-libnpp \
    --extra-cflags="-I$P/include" --extra-ldflags="-L$P/lib -static -Wl,--no-insert-timestamp" \
    --extra-libs="-lstdc++ -lwinpthread"
  make -j"$J" )

echo "== package"
D=$B/pkg/$NAME; mkdir -p "$D/bin" "$D/licenses"
cp "$B/ffmpeg/ffmpeg.exe" "$B/ffmpeg/ffprobe.exe" "$D/bin/"
$H-strip "$D/bin/ffmpeg.exe" "$D/bin/ffprobe.exe"
cp "$B/ffmpeg/COPYING.GPLv3" "$D/LICENSE"
cp "$B/ffmpeg/COPYING.GPLv2" "$B/ffmpeg/COPYING.LGPLv3" "$B/ffmpeg/COPYING.LGPLv2.1" "$D/licenses/"
cp "$B/ffmpeg/LICENSE.md" "$D/licenses/ffmpeg-LICENSE.md"
cp "$B/x264/COPYING" "$D/licenses/x264-GPLv2.txt"
cp "$B/x265/COPYING" "$D/licenses/x265-GPLv2.txt"
cp "$B/aom/LICENSE" "$D/licenses/libaom-BSD-2-Clause.txt"
cp "$B/aom/PATENTS" "$D/licenses/libaom-PATENTS.txt"
cp "$B/zlib/LICENSE" "$D/licenses/zlib.txt"
cp "$B/amf/LICENSE.txt" "$D/licenses/amf-headers-MIT.txt"
cp "$B/libvpl/LICENSE" "$D/licenses/libvpl-MIT.txt"
# The compiler runtime is linked in statically.
for f in /usr/share/doc/gcc-mingw-w64-base/copyright /usr/share/doc/mingw-w64-common/copyright /usr/share/doc/mingw-w64-x86-64-dev/copyright; do
  [ -f "$f" ] && cp "$f" "$D/licenses/toolchain-$(basename "$(dirname "$f")").txt"
done
{
  echo "FFmpeg 9.1 for MTBStudioX (Windows x64). CPU codecs, AMD AMF, Intel Quick Sync. No NVIDIA/CUDA."
  echo "License of the combined programs: GNU GPL version 3 (LICENSE)."
  echo "Built with tools/ffmpeg/build_ffmpeg.sh. $($H-gcc-posix --version | head -1)"
  echo; echo "Corresponding source (name url ref commit):"; grep -v '^#' "$HERE/sources.lock"
  echo; echo "ffmpeg configuration:"; grep -m1 'FFMPEG_CONFIGURATION' "$B/ffmpeg/config.h"
} > "$D/README.txt"
find "$B/pkg" -exec touch -d '2026-01-01T00:00:00Z' {} +
rm -f "$OUT/$NAME.zip"
( cd "$B/pkg" && find "$NAME" -type f | LC_ALL=C sort | TZ=UTC zip -X -9 -q "$OUT/$NAME.zip" -@ )
( cd "$OUT" && sha256sum "$NAME.zip" | tee "$NAME.zip.sha256" )
