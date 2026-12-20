#!/bin/bash
# Build the Linux / Steam Deck release locally (nothing is uploaded or tagged). Run inside the WSL build
# tree (/root/forza3, synced by tools/wsl_sync.sh) after building linux-amd64-relwithdebinfo:
#   bash tools/make_release_linux.sh [version]
# Makes, from one folder (RecompLauncher's "same folder" rule):
#   dist/forza3-v<version>-linux-x86_64.tar.gz   always
#   dist/forza3-v<version>-linux-x86_64.AppImage only with an AppImage type-2 runtime in
#                                                 tools/appimage/runtime-x86_64 (not shipped in the repo;
#                                                 waiting on the owner's OK for this game, PLAN)
# Folder: AppRun, forza3.desktop, forza3-port.png (+ .DirIcon), recomplauncher.json, README.txt, VERSION,
# licenses/, usr/bin/ (forza3, librexruntime / librexgpu-xenos, forza3.toml = the shipped settings).
# No portable.txt: beside the program is usr/bin, which updates replace (and a mounted AppImage is read
# only), so the game writes to RECOMPLAUNCHER_DATA or ~/.local/share/forza3 (src/forza3_app.h).
# No game files, nothing made from the game, no test tools. Built on Ubuntu 24.04 (needs glibc 2.38+;
# SteamOS 3.9 has 2.43) with -march=x86-64-v3 (AVX2).
set -eu
cd "$(dirname "$0")/.."
VERSION="${1:-0.1.0}"
BUILD="${BUILD:-out/build/linux-amd64-relwithdebinfo}"
SDK_OUT="${SDK_OUT:-third_party/rexglue-sdk/out/linux-amd64}"
NAME="forza3-v$VERSION-linux-x86_64"
OUT="dist/$NAME"
SCHEMA="${SCHEMA:-/mnt/f/Xbox 360 Recomps/_shared/recomplauncher-docs/recomplauncher.schema.json}"
if [ -f "$SCHEMA" ]; then python3 tools/check_manifest.py packaging/recomplauncher.json "$SCHEMA"; fi
rm -rf "$OUT" && mkdir -p "$OUT/usr/bin" "$OUT/licenses"
cp "$BUILD/forza3" "$SDK_OUT"/librexruntime*.so "$SDK_OUT"/librexgpu-xenos*.so "$OUT/usr/bin/"
strip --strip-debug "$OUT/usr/bin/forza3" "$OUT"/usr/bin/*.so
cp config/forza3.runtime.toml "$OUT/usr/bin/forza3.toml"
cp packaging/AppRun packaging/forza3.desktop packaging/forza3-port.png packaging/recomplauncher.json \
   packaging/README.txt "$OUT/"
sed -i 's/\r$//' "$OUT/AppRun" "$OUT/forza3.desktop"
chmod 755 "$OUT/AppRun" "$OUT/usr/bin/forza3"
ln -s forza3-port.png "$OUT/.DirIcon"
printf '%s' "$VERSION" > "$OUT/VERSION"
cp LICENSE "$OUT/licenses/forza3-pc-port-GPL-3.0.txt"
cp third_party/rexglue-sdk/LICENSE "$OUT/licenses/rexglue-sdk.txt"
for dir in third_party/rexglue-sdk/thirdparty/*/; do
  lib=$(basename "$dir")
  found=$(find "$dir" -maxdepth 1 -type f -iregex '.*/\(license\|copying\|copyright\|notice\|unlicense\)[^/]*' | head -3)
  [ -n "$found" ] || found=$(find "$dir" -maxdepth 2 -type f -iregex '.*/\(license\|copying\|copyright\|unlicense\)[^/]*' | head -3)
  for f in $found; do cp "$f" "$OUT/licenses/$lib-$(basename "$f")"; done
done
tar -C dist -czf "dist/$NAME.tar.gz" "$NAME"
echo "release: dist/$NAME.tar.gz ($(du -h "dist/$NAME.tar.gz" | cut -f1))"
RUNTIME=tools/appimage/runtime-x86_64
if [ -f "$RUNTIME" ]; then
  rm -f "dist/$NAME.squashfs" "dist/$NAME.AppImage"
  mksquashfs "$OUT" "dist/$NAME.squashfs" -root-owned -noappend -comp zstd -quiet -no-progress
  cat "$RUNTIME" "dist/$NAME.squashfs" > "dist/$NAME.AppImage"
  rm "dist/$NAME.squashfs"
  chmod 755 "dist/$NAME.AppImage"
  echo "release: dist/$NAME.AppImage ($(du -h "dist/$NAME.AppImage" | cut -f1))"
else
  echo "no AppImage: put the AppImage type-2 runtime at $RUNTIME (see tools/appimage/README.txt)"
fi
