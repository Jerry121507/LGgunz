"""Generate the self-contained iPad resources on the build Mac. No network or runtime server."""
import json
import re
import zipfile
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'Windows'))
import server as game

POLICY = ("default-src 'none'; script-src gunzlocal: 'unsafe-inline' 'wasm-unsafe-eval'; "
          "style-src gunzlocal: 'unsafe-inline'; connect-src gunzlocal:; "
          "img-src gunzlocal: data: blob:; media-src gunzlocal: blob: data:; "
          "object-src 'none'; base-uri 'none'; form-action 'none'")
VIEW = '<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">'
EXTRAS = ('<link rel="stylesheet" href="settings.css"><link rel="stylesheet" href="pad.css">'
          '<script src="settings.js"></script><script defer src="pad.js"></script>')

def prepare(out):
    def write(name, data):
        file = out / name
        file.parent.mkdir(exist_ok=True, parents=True)
        file.write_bytes(data)

    # Reuse the repository's asset reader, without reading a player's local preferences.
    with tempfile.TemporaryDirectory() as tmp:
        game.PREF = Path(tmp) / 'empty.json'
        g = game.Game()
    if g.errors:
        raise ValueError(g.errors)
    catalog = g.catalog()
    for path in g.assets:
        write('game-data/' + path, game.original(path))
    for path, file in g.overrides.items():
        write('overrides/' + path, game.bounded(ROOT, file))
    for i, file in enumerate(g.map_files):
        if not file:
            continue
        write('game-data/Maps/' + file.stem.lower() + '.mrs', game.bounded(ROOT, file))
        cover = g.previews.get('/preview/' + str(i))
        if cover:
            write('preview/' + str(i) + cover.suffix.lower(), game.bounded(ROOT, cover, 24 * game.M))
        catalog['maps'][i]['external'] = False
    target = next((f for f in g.skins if f and f.name.lower() == game.TARGET), None)
    bot = game.outfit(ROOT, target, game.original, 'target_') if target else None
    for i, skin in enumerate(g.skins):
        player = game.outfit(ROOT, skin, game.original)
        for group, opponent in [('solo', None), ('practice', bot)]:
            data = game.combined(game.original, player, opponent)
            if data:
                write('outfits/%s-%d.mrs' % (group, i), data)
    write('catalog.json', json.dumps(catalog, ensure_ascii=False).encode())
    write('mist.txt', game.mist_mask().encode())
    for name,file in g.static.items():
        if name in ('/windows.js','/icon.swift','/skyline.js'):
            continue
        data = file.read_bytes()
        if file.suffix == '.html':
            html = data.decode()
            html = re.sub(r'<meta [^>]*viewport[^>]*>', '', html, flags=re.I)
            if name == '/Lobby.html':
                html = html.replace('LOBBY_POLICY', POLICY)
            else:
                html = html.replace('<head>', '<head><meta http-equiv="Content-Security-Policy" content="'+POLICY+'">', 1)
            html = html.replace('</head>', VIEW + EXTRAS + '</head>', 1)
            if POLICY not in html or EXTRAS not in html:
                raise ValueError('HTML template changed: ' + name)
            data = html.encode()
        write(name[1:], data)
    for name in ('pad.js','pad.css'):
        write(name, (HERE/name).read_bytes())
    for name in ('LICENSE','src/wasm/Nacl-LICENSE.txt'):
        write(Path(name).name, (ROOT/'whiplash-gunz'/name).read_bytes())
    write('Credits.txt', (ROOT/'README.md').read_text(encoding='utf-8').split('## 来源')[-1].encode())
    for i, skin in enumerate(g.skins):
        if skin and skin.suffix.lower() == '.zip':
            with zipfile.ZipFile(skin) as archive:
                for name in archive.namelist():
                    if name.lower() == 'credits.txt' and archive.getinfo(name).file_size < 262144:
                        write('Credits-%d.txt' % i, archive.read(name))
    print('Packed', len(g.assets), 'assets,', len(g.maps), 'maps,', len(g.skins), 'character choices')

if __name__ == '__main__':
    dest = Path(sys.argv[1]).resolve()
    if dest.name != 'Site' or dest == ROOT or (dest.exists() and any(dest.iterdir()) and not (dest/'.lg-generated').exists()):
        sys.exit('Use an empty output directory named Site.')
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        staged = Path(tmp)/'Site'
        prepare(staged)
        (staged/'.lg-generated').touch()
        if dest.exists():
            dest.rename(Path(tmp)/'old')
        staged.rename(dest)
