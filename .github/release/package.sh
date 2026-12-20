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
ditto -c -k --norsrc --keepParent "$base" "$out/LGgunz-1.27-macOS-arm64.zip"
python3 'Export GunZ Windows.command' "$out/LGgunz-1.27-Windows-x64.zip"
python3 Web/build.py
python3 - "$out/LGgunz-1.27-Web.zip" <<'PYWEB'
from pathlib import Path
import json, sys, zipfile
site = Path("Web/dist")
with zipfile.ZipFile(sys.argv[1],"x",zipfile.ZIP_DEFLATED,compresslevel=2) as z:
    for item in sorted(site.rglob("*")):
        if item.is_file() and not item.name.startswith("."):
            z.write(item,item.relative_to(site).as_posix())
manifest = json.loads(Path("whiplash-gunz/build-release/hash_manifest.json").read_text())
with zipfile.ZipFile(sys.argv[1]) as z:
    required = {"index.html","GunzWasm.html","sw.js","catalog.js","pad.js",
                "game-data/Maps/town.mrs","game-data/Maps/thunderstruck.mrs",
                manifest["GunzWasm.wasm"],manifest["GunzWasm.js"]}
    if z.testzip() or required.difference(z.namelist()):
        raise RuntimeError("Invalid Web archive")
PYWEB
(cd "$out" && shasum -a 256 LGgunz-1.27-*.zip > SHA256SUMS.txt)
