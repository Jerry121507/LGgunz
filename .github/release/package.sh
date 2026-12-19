#!/bin/bash
set -euo pipefail
out="${1:?Output directory required}"
mkdir -p "$out"
out=$(cd "$out" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
base="$tmp/LGgunz"
mkdir -p "$base"
GUNZ_APP="$base/GunZ.app" bash MacApp/build.sh
cp -R Maps Skins Effects Interface Sound Model system_ogz_v2.mrs model_ogz.mrs 本地运行说明.txt "$base/"
cp whiplash-gunz/LICENSE whiplash-gunz/src/wasm/Nacl-LICENSE.txt "$base/"
find "$base" -type f \( -name .DS_Store -o -name .gitkeep \) -delete
codesign --verify --deep --strict "$base/GunZ.app"
ditto -c -k --norsrc --keepParent "$base" "$out/LGgunz-1.26-macOS-arm64.zip"
python3 'Export GunZ Windows.command' "$out/LGgunz-1.26-Windows-x64.zip"
(cd "$out" && shasum -a 256 LGgunz-1.26-*.zip > SHA256SUMS.txt)
