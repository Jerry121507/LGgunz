"""Export a standalone, subdirectory-safe static site from the desktop build."""
import gzip
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'Windows'))
import server as game

SITE = HERE / 'dist'
HEAD = '''<link rel="icon" href="icon.png"><link rel="manifest" href="app.webmanifest">
<link rel="stylesheet" href="settings.css"><link rel="stylesheet" href="pad.css" media="(pointer: coarse)">
<link rel="stylesheet" href="web.css"><script src="catalog.js"></script><script src="web.js"></script>
<script src="windows.js"></script><script src="host.js"></script><script src="settings.js"></script>
<script defer src="weapons.js"></script><script defer src="pad.js"></script>'''

def build(out):
    def write(name, data):
        file = out / name
        if out not in file.resolve().parents:
            raise ValueError(name)
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(data if isinstance(data, bytes) else data.encode('utf8'))

    # Never bake the current player's preferences, photo or session token into HTML.
    with tempfile.TemporaryDirectory() as tmp:
        game.PREF = Path(tmp) / 'empty.json'
        g = game.Game()
    if g.errors:
        raise ValueError(g.errors)
    catalog = g.catalog()
    catalog.update(base=game.BASE, mist=game.mist_mask(), assets=list(g.assets))
    # Bound individual uploads for static hosts with file size limits.
    catalog['parts'] = {}
    chunk = 12 * game.M
    for key in g.assets:
        path = 'game-data/' + key
        data = game.original(key)
        if len(data) <= chunk:
            write(path, data)
            continue
        catalog['parts'][path] = []
        for i in range(0, len(data), chunk):
            part = path + '.%d.bin' % (i // chunk)
            write(part, data[i:i+chunk])
            catalog['parts'][path].append(part)
    for key, file in g.overrides.items():
        write('overrides/' + key, game.bounded(ROOT, file))
    for i, file in enumerate(g.weapons):
        write('weapon-file/%d.bin' % i, game.bounded(ROOT, file, 32 * game.M))
    for i, file in enumerate(g.map_files):
        if not file:
            continue
        key = 'Maps/' + file.stem.lower() + '.mrs'
        if key in g.assets:
            raise ValueError('Duplicate built-in map: ' + key)
        write('game-data/' + key, game.bounded(ROOT, file))
        catalog['maps'][i]['external'] = False
        cover = g.previews.get('/preview/' + str(i))
        if cover:
            path = 'preview/%d%s' % (i, cover.suffix.lower())
            write(path, game.bounded(ROOT, cover, 24 * game.M))
            catalog['maps'][i]['preview'] = path

    # Use the same outfit assembler as desktop, including Thunderstruck's Bot.
    target = next((f for f in g.skins if f and f.name.lower() == game.TARGET), None)
    bot = game.outfit(ROOT, target, game.original, 'target_') if target else None
    for i, skin in enumerate(g.skins):
        player = game.outfit(ROOT, skin, game.original)
        for group, opponent in [('solo', None), ('practice', bot)]:
            data = game.combined(game.original, player, opponent)
            if data:
                path = 'outfits/%s-%d.bin' % (group, i)
                write(path, gzip.compress(data, compresslevel=2, mtime=0))
                catalog['skins'][i][group] = path
        if skin and skin.suffix.lower() == '.zip':
            with zipfile.ZipFile(skin) as archive:
                for entry in archive.infolist():
                    if entry.filename.lower() == 'credits.txt' and entry.file_size < 262144:
                        write('Credits-%d.txt' % i, archive.read(entry))
    write('catalog.js', 'window.LGCatalog=' + json.dumps(catalog, separators=(',', ':')) + ';')
    for key, file in g.static.items():
        if key == '/skyline.js':
            continue
        data = file.read_bytes()
        if file.suffix == '.html':
            html = data.decode('utf8')
            policy = game.POLICY.split('; frame-ancestors')[0] + "; worker-src 'self'; manifest-src 'self'; form-action 'none'"
            if key == '/Lobby.html':
                key = '/index.html'
                html = html.replace('LOBBY_POLICY', policy).replace('⌘ L', 'F3').replace('⌘ R','F5').replace('⌘R','F5')
                html = html.replace('GunZ · 离线大厅', 'LGgunz · 单人练习')
            else:
                html = html.replace('<head>', '<head><meta http-equiv="Content-Security-Policy" content="'+policy+'">', 1)
                html = html.replace('<script async src=GunzWasm-', '<script defer src=GunzWasm-')
                # Switch only the asset reader. The compiled game and its loader stay intact.
                hook = 'window.gunzFetchLocal=gunzFetchLocal;'
                if html.count(hook) != 1:
                    raise ValueError('Check the WebAssembly asset reader')
                html = html.replace(hook, 'window.gunzFetchLocal=window.LGWeb.asset;')
            if html.count('</head>') != 1 or policy not in html:
                raise ValueError('Check the HTML template: ' + key)
            data = html.replace('</head>', HEAD + '</head>')
        write(key[1:], data)
    for name in ('pad.js', 'pad.css'):
        write(name, (ROOT/'iPad'/name).read_bytes())
    for name in ('web.js','web.css','icon.png','app.webmanifest'):
        write(name,(HERE/name).read_bytes())
    for name in ('LICENSE','src/wasm/Nacl-LICENSE.txt'):
        write(Path(name).name, (ROOT/'whiplash-gunz'/name).read_bytes())
    write('Credits.txt', (ROOT/'README.md').read_text('utf8').split('## 来源')[-1])
    files, hashes = {}, {}
    version = hashlib.sha256()
    for f in sorted(out.rglob('*')):
        if f.is_file():
            name = f.relative_to(out).as_posix()
            files[name] = f.stat().st_size
            version.update(name.encode())
            hashes[name] = hashlib.sha256(f.read_bytes()).hexdigest()
            version.update(hashes[name].encode())
    worker = (HERE/'sw.js').read_bytes()
    version.update(worker)
    write('sw.js', 'const VERSION="%s",FILES=%s,HASHES=%s;\n' % (version.hexdigest()[:16],json.dumps(files),json.dumps(hashes)) + worker.decode())
    print('LGgunz Web · %d maps · %d characters · %.1f MiB · %s' %
          (len(g.maps),len(g.skins),sum(files.values())/game.M,version.hexdigest()[:16]))

if __name__ == '__main__':
    if SITE.is_symlink() or (SITE.exists() and not (SITE/'.lg-generated').is_file()):
        sys.exit('Refusing to overwrite an unrelated Web/dist directory')
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        staged = Path(tmp)/'dist'
        staged.mkdir()
        build(staged)
        (staged/'.lg-generated').touch()
        if SITE.exists():
            SITE.rename(Path(tmp)/'previous')
        staged.rename(SITE)
