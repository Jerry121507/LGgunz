#!/usr/bin/python3
"""Package the current shared game build for offline use on another computer."""
import json
import os
import sqlite3
import sys
import time
import zipfile
from pathlib import Path
from contextlib import closing

root=Path(__file__).resolve().parent
def files():
    for name in ['Start GunZ Windows.cmd','Windows 启动说明.txt','Effects/BloodMist/使用说明.txt','Town.data','whiplash-gunz/LICENSE','whiplash-gunz/src/wasm/Nacl-LICENSE.txt']:
        yield root/name
    build=root/'whiplash-gunz'/'build-release'
    manifest=build/'hash_manifest.json'
    yield manifest
    yield build/'GunzWasm.html'
    for name in json.loads(manifest.read_text('utf8')).values():
        path=build/name
        if build not in path.resolve().parents:
            raise ValueError('无效的编译清单路径')
        yield path
    for f in (root/'MacApp').iterdir():
        if f.suffix.lower() in ('.html','.css','.js','.jpg','.jpeg','.png') and not f.name.startswith('.'):
            yield f
    mask=root/'Effects/BloodMist/mist.png'
    if mask.is_file() and mask.resolve()==mask and mask.stat().st_size<=2097152:
        yield mask
    for d in ['Windows','Maps','Skins']:
        for f in (root/d).rglob('*'):
            rel=f.relative_to(root)
            if any(part.startswith('.') or part in ('__MACOSX','__pycache__') for part in rel.parts):
                continue
            if f.is_file() and not f.is_symlink() and f.resolve()==f:
                if d=='Maps' and f.suffix.lower() not in ('.jpg','.jpeg','.png','.mrs'):
                    continue
                yield f
    with closing(sqlite3.connect((root/'Town.data').as_uri()+'?mode=ro&immutable=1',uri=True)) as db:
        for (name,) in db.execute('SELECT path FROM files'):
            if name.startswith('Maps/'):
                continue
            f=root/name
            if f.is_file() and not f.is_symlink() and f.resolve()==f:
                yield f

def main():
    out=Path(sys.argv[1]).absolute() if len(sys.argv)>1 else root/('GunZ-Windows-'+time.strftime('%Y%m%d-%H%M%S')+'.zip')
    if out.exists():
        raise FileExistsError(out)
    temp=out.with_suffix('.partial')
    required=['Windows/runtime/python.exe','Windows/server.py','Windows/bridge.js','MacApp/Lobby.html','MacApp/settings.js']
    paths=sorted(set(files()))
    if not all(root/k in paths for k in required):
        raise ValueError('启动器或界面文件缺失')
    print('正在打包当前地图、皮肤和游戏版本…',flush=True)
    names=set()
    with zipfile.ZipFile(temp,'x',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
        for path in paths:
            if not path.is_file() or path.resolve()!=path or root not in path.resolve().parents:
                raise ValueError('文件不可用 '+str(path))
            name='Gunz/'+path.relative_to(root).as_posix()
            if name.casefold() in names or any(c in name for c in '<>:"|?*\\'):
                raise ValueError('文件名在 Windows 上有冲突 '+name)
            names.add(name.casefold())
            z.write(path,name)
    with zipfile.ZipFile(temp) as z:
        bad=z.testzip()
        if bad:
            raise ValueError('校验失败 '+bad)
    temp.rename(out)
    print('打包完成',out,flush=True)

if __name__=='__main__':
    main()
