#!/bin/bash
# Fetch binary SDKs in the build tree. No system package installation.
set -euo pipefail
trap 'echo "Failed at line $LINENO: $BASH_COMMAND" >&2' ERR
export MACOSX_DEPLOYMENT_TARGET=15.0
sw_vers
uname -m
mkdir -p build/sdk
cd build/sdk
root=$PWD
fetch() {
  local name=$1 hash=$2 url=$3
  if ! test -s "$name"; then
    local options=(-fsSL --proto '=https' --proto-redir '=https' --connect-timeout 20 --max-time 240 --retry 4 --retry-all-errors)
    if [[ "$name" == devel.pkg ]]; then
      # Retry interrupted transfers in 64 MiB pieces, then verify the full package.
      local size=751614321 step=67108864 i start end piece pid
      local jobs=()
      for ((i=0;i*step<size;i++)); do
        start=$((i*step))
        end=$((start+step-1))
        if ((end>=size)); then end=$((size-1)); fi
        piece=$(printf 'devel.part-%03d' "$i")
        curl "${options[@]}" -r "$start-$end" "$url" -o "$piece" &
        jobs+=("$!")
        if (( ${#jobs[@]} == 3 || end==size-1 )); then
          for pid in "${jobs[@]}"; do wait "$pid"; done
          jobs=()
        fi
      done
      cat devel.part-* > "$name"
    else
      curl "${options[@]}" "$url" -o "$name"
    fi
  fi
  echo "$hash  $name" | shasum -a 256 -c -
}
fetch qt.7z c4dfc40f1be702eaa08e08cf87a749c44c55e5eb09e46a7933f18ab4b7ca7ac7 \
  'https://download.qt.io/online/qtsdkrepository/mac_x64/desktop/qt6_683/qt6_683/qt.qt6.683.clang_64/6.8.3-0-202503201723qtbase-MacOS-MacOS_14-Clang-MacOS-MacOS_14-X86_64-ARM64.7z' &
qt=$!
fetch plist.tar.bz2 4319a1c0941d8f6613246d107943a153b54cc0cfc55ae40ab735a1fe253b915e \
  https://github.com/libimobiledevice/libplist/releases/download/2.9.0/libplist-2.9.0.tar.bz2 &
plist=$!
base=https://gstreamer.freedesktop.org/data/pkg/osx/1.28.6
fetch runtime.pkg a8eb366c59b7e9e5dc049848fed6bcd203a8878aa7517c051639fda78797c6ad "$base/gstreamer-1.0-1.28.6-universal.pkg" &
runtime=$!
fetch devel.pkg 177b1428d0f47b844e7bff2aeeb22047686d802eba21580dab52f4a6fe1dcf02 "$base/gstreamer-1.0-devel-1.28.6-universal.pkg" &
dev=$!
wait "$qt"
seven=$(command -v 7zz || command -v 7z)
"$seven" x -y -oqt qt.7z '-xr!*.dSYM' &
unzipqt=$!
wait "$plist"
tar xf plist.tar.bz2
(cd libplist-2.9.0 && ./configure --quiet --prefix="$root/plist" --without-cython \
  --disable-dependency-tracking --disable-static CFLAGS="-O2 -arch x86_64 -arch arm64" \
  CXXFLAGS="-O2 -arch x86_64 -arch arm64" LDFLAGS="-arch x86_64 -arch arm64" && \
  make -s -j3 -C libcnary && make -s -j3 -C src && make -s -C src install && make -s -C include install) &
buildplist=$!
wait "$unzipqt"
printf '[Paths]\nPrefix=..\n' > qt/bin/qt.conf
ls qt/lib/QtCore.framework
wait "$runtime"
wait "$dev"
mkdir -p gst
for part in runtime devel; do
  if [[ ! -d "$part-expanded" ]]; then
    pkgutil --expand-full "$part.pkg" "$part-expanded"
  fi
  ls "$part-expanded"
  for path in "$part-expanded"/*.pkg/Payload; do
    [[ "$path" == */osx-framework-* ]] && continue
    [[ -d "$path" ]] || continue
    # Headers, runtime and license texts. Static archives and debug
    # symbols from the development package aren't needed.
    rsync -a --exclude='*.a' --exclude='*.dSYM' "$path/" gst/
  done
done
wait "$buildplist"
lipo -verify_arch arm64 x86_64 plist/lib/libplist-2.0.dylib
ls gst/lib/gstreamer-1.0
ls gst/lib/libgstapp* gst/include/gstreamer-1.0/gst/gst.h
otool -L gst/lib/gstreamer-1.0/libgstlibav.dylib
lipo -verify_arch arm64 x86_64 gst/lib/libcrypto.3.dylib
df -h .
