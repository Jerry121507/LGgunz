#!/bin/bash
set -eo pipefail
cd "$(dirname "$0")"
base="${GUNZ_ROOT:-$(cd .. && pwd)}"
app="${GUNZ_APP:-$base/GunZ.app}"
ct="$app/Contents"
res="$ct/Resources"
test -f "$base/Town.data" && test -f "$base/whiplash-gunz/build-release/hash_manifest.json" || exit 1
mkdir -p "$ct/MacOS" "$res/Site"
objdir=$(mktemp -d)
trap 'rm -f "$objdir/FrameRate.o"; rmdir "$objdir"' EXIT
xcrun clang -target arm64-apple-macosx14.0 -fobjc-arc -c FrameRate.m -o "$objdir/FrameRate.o"
xcrun swiftc -O -import-objc-header FrameRate.h "$objdir/FrameRate.o" -target arm64-apple-macosx14.0 -framework WebKit -framework AppKit -lsqlite3 -lz SkinArchive.swift SkinELU.swift Skins.swift Library.swift Wallpaper.swift Weapons.swift main.swift -o "$ct/MacOS/GunZ"
cp -c "$base/Town.data" "$res/Town.data" || cp "$base/Town.data" "$res/Town.data"
cp "$base/whiplash-gunz/LICENSE" "$res/LICENSE"
cp "$base/whiplash-gunz/src/wasm/Nacl-LICENSE.txt" "$res/"
cp host.js "$res/"
if test -f GunZ.icns;then cp GunZ.icns "$res";fi
python3 - "$ct" "$base" <<'PY'
import sys,plistlib,json,shutil
from pathlib import Path
ct=Path(sys.argv[1])
src=Path(sys.argv[2])/'whiplash-gunz/build-release'
dest=ct/'Resources/Site'
manifest=json.loads((src/'hash_manifest.json').read_text())
for name,path in manifest.items():
 if name=='gunz_post.js': continue
 file=dest/path
 file.parent.mkdir(parents=True,exist_ok=True)
 shutil.copy2(src/path,file)
policy="default-src 'none'; script-src gunzlocal: 'unsafe-inline' 'wasm-unsafe-eval'; connect-src gunzlocal:; style-src gunzlocal: 'unsafe-inline'; img-src gunzlocal: data: blob:; media-src gunzlocal: data: blob:; base-uri 'none'; form-action 'none'"
panel = '<script defer src="weapons.js"></script><link rel="stylesheet" href="settings.css"><script src="settings.js"></script>'
s=(src/'GunzWasm.html').read_text().replace('<head>','<head><meta http-equiv="Content-Security-Policy" content="'+policy+'">')
(dest/'GunzWasm.html').write_text(s.replace('</head>',panel+'</head>'))
(dest/'Lobby.html').write_text(Path('Lobby.html').read_text().replace('LOBBY_POLICY',policy).replace('</head>',panel+'</head>'))
for name in ['weapons.js','lobby.css','lobby.js','background.jpg','settings.js','settings.css']:
 shutil.copy2(name,dest/name)
(ct/'Info.plist').write_bytes(plistlib.dumps(dict(CFBundleName='GunZ',CFBundleDisplayName='GunZ',CFBundleExecutable='GunZ',CFBundleIdentifier='local.jerry.gunz.town',CFBundlePackageType='APPL',CFBundleVersion="33",CFBundleShortVersionString="1.27",CFBundleIconFile='GunZ',NSHighResolutionCapable=True,LSMinimumSystemVersion='14.0',NSPrincipalClass='NSApplication',NSDisableAutomaticTermination=True)))
PY

xattr -d com.apple.FinderInfo "$app" 2>/dev/null || true
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
