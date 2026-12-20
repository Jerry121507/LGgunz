"""Loopback-only desktop adapter. The game and UI come from the shared build."""
import contextlib
import base64
import hashlib
import http.server
import json
import os
import secrets
import sqlite3
import subprocess
import sys
import threading
import time
import webbrowser
from pathlib import Path
from urllib.parse import unquote, urlsplit

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from assets import BASE,TARGET,M,Archive,bounded,check,combined,outfit,regular
import re

ROOT=HERE.parent
UI=ROOT/'MacApp'
BUILD=ROOT/'whiplash-gunz'/'build-release'
DB=(ROOT/'Town.data').as_uri()+'?mode=ro&immutable=1'
HOME=Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'GunZOffline'
PREF=HOME/'preferences.json'
WEAPON='model_ogz.mrs'
WEAPON_TYPES=('.glb','.png','.jpg','.jpeg')
PHOTO=HOME/'wallpaper.jpg'
POLICY=("default-src 'none'; script-src 'self' 'unsafe-inline' 'wasm-unsafe-eval'; "
        "style-src 'self' 'unsafe-inline'; connect-src 'self'; img-src 'self' data: blob:; "
        "media-src 'self' data: blob:; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'")
MIME={'.js':'text/javascript; charset=utf-8','.css':'text/css; charset=utf-8','.wasm':'application/wasm',
      '.jpg':'image/jpeg','.jpeg':'image/jpeg','.png':'image/png','.ogg':'audio/ogg','.html':'text/html; charset=utf-8'}
LOCK=threading.RLock()
TOKEN=secrets.token_urlsafe(24)
LAST=time.monotonic()

def store(path,data):
    HOME.mkdir(parents=True,exist_ok=True)
    temp=path.with_suffix('.tmp')
    temp.write_bytes(data)
    temp.replace(path)

def original(key):
    with contextlib.closing(sqlite3.connect(DB,uri=True)) as db:
        data,sha=db.execute('SELECT content,sha256 FROM files WHERE path=?',(key,)).fetchone()
    check(hashlib.sha256(data).hexdigest()==sha,'内置资源校验失败 '+key)
    return data

def scan_dir(folder):
    if not folder.is_dir() or folder.resolve()!=folder:
        return []
    return sorted((f for f in folder.iterdir() if not f.name.startswith('.') and not f.is_symlink()),key=lambda f:f.name.lower())

def mist_mask():
    try:
        data=bounded(ROOT,ROOT/'Effects/BloodMist/mist.png',2*M)
        if len(data)>=33 and data.startswith(b'\x89PNG\r\n\x1a\n\0\0\0\rIHDR') and all(
                0<int.from_bytes(data[i:i+4],'big')<=2048 for i in (16,20)):
            return base64.b64encode(data).decode('ascii')
    except (ValueError,OSError):
        pass
    return ''

def find_build():
    manifest=json.loads((BUILD/'hash_manifest.json').read_text('utf8'))
    files={'/GunzWasm.html':BUILD/'GunzWasm.html','/Lobby.html':UI/'Lobby.html','/windows.js':HERE/'bridge.js'}
    for key in ('GunzWasm.js','GunzWasm.wasm'):
        check(key in manifest,'编译产物不完整')
    for key,name in manifest.items():
        if key=='gunz_post.js':
            continue
        file=BUILD/name
        check(BUILD in file.resolve().parents and file.suffix in MIME and regular(ROOT,file),'缺少 '+name)
        files['/'+name]=file
    for f in scan_dir(UI):
        if f.suffix.lower() in ('.css','.js','.jpg','.png','.jpeg') and regular(ROOT,f):
            files['/'+f.name]=f
    for f in files.values():
        check(regular(ROOT,f),'缺少 '+f.name)
    return files

class Game:
    def __init__(self):
        check((ROOT/'Town.data').is_file(),'请保留同目录的 Town.data')
        self.static=find_build()
        with contextlib.closing(sqlite3.connect(DB,uri=True)) as db:
            self.assets=dict(db.execute('SELECT path,length(content) FROM files'))
        check('Maps/town.mrs' in self.assets and BASE in self.assets,'Town.data 不完整')
        try:
            self.pref=json.loads(PREF.read_text('utf8'))
            check(isinstance(self.pref,dict))
        except (ValueError,OSError):
            self.pref={}
        self.selected={}
        self.skin=None
        self.refresh()

    def save(self,**changes):
        self.pref.update(changes)
        store(PREF,json.dumps(self.pref,ensure_ascii=False).encode())

    def refresh(self):
        self.static=find_build()
        self.maps=[dict(name='Town',size=self.assets['Maps/town.mrs'],external=False,preview=False)]
        self.map_files=[None]
        self.previews={}
        self.skins=[None]
        self.weapons=[f for f in scan_dir(ROOT/'Weapons') if f.suffix.lower() in WEAPON_TYPES
                      and regular(ROOT,f) and 0<f.stat().st_size<=32*M]
        self.weapon=self.pref.get('weapon',dict(id='auto'))
        if not isinstance(self.weapon,dict) or self.weapon.get('id') not in ['auto','stock','r99']+[f.name for f in self.weapons]:
            self.weapon=dict(id='auto')
        self.overrides={}
        self.errors=[]
        names=set()
        for f in scan_dir(ROOT/'Maps'):
            if f.suffix.lower()!='.mrs':
                continue
            try:
                key=f.stem.lower()
                check(re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_ -]{0,30}',f.stem) and key not in names and not key.endswith(' '))
                data=bounded(ROOT,f)
                check(key+'.rs' in {x.lower() for x in Archive(data,512*M).entries})
                names.add(key)
                i=len(self.maps)
                for ext in ('.jpg','.png','.jpeg'):
                    cover=f.with_suffix(ext)
                    if regular(ROOT,cover):
                        self.previews['/preview/'+str(i)]=cover
                        break
                self.maps.append(dict(name=f.stem,size=len(data),external=True,preview=('/preview/'+str(i)) in self.previews))
                self.map_files.append(f)
            except Exception:
                self.errors.append(f.name+' 地图包无效或重名')
        for f in scan_dir(ROOT/'Skins'):
            if f.resolve()==f and (f.is_dir() or f.suffix.lower() in ('.zip','.elu','.mrs')):
                self.skins.append(f)
        for key in self.assets:
            f=ROOT/key
            if key.startswith('Maps/') or not regular(ROOT,f):
                continue
            try:
                data=bounded(ROOT,f)
                if f.suffix.lower()=='.ogg':
                    check(data.startswith(b'OggS'))
                else:
                    Archive(data,512*M)
                self.overrides[key]=f
            except Exception:
                self.errors.append(key+' 资源包无效')
        self.skin_idx=next((i for i,f in enumerate(self.skins) if f and f.name==self.pref.get('skin')),0)
        self.index=next((i for i,f in enumerate(self.map_files) if f and f.name==self.pref.get('map')),0)

    def weapon_catalog(self):
        names=[f.name for f in self.weapons]
        profiles={k:v for k,v in self.pref.get('weaponFits',{}).items() if k in names}
        return dict(files=names,choice=self.weapon,profiles=profiles)

    def import_weapon(self,name,data):
        folder=ROOT/'Weapons'
        check(folder.resolve()==folder and name==Path(name).name and not name.startswith('.')
              and not re.search(r'[<>:"/\\|?*\x00-\x1f]',name) and Path(name).suffix.lower() in WEAPON_TYPES)
        folder.mkdir(exist_ok=True)
        with (folder/name).open('xb') as f:
            f.write(data)
        self.refresh()
        return self.weapon_catalog()

    def catalog(self):
        skins=[dict(name='原版女角色',kind='内置')]+[dict(name=f.name if f.is_dir() else f.stem,kind='套装' if f.is_dir() else f.suffix[1:].upper()) for f in self.skins[1:]]
        return dict(weapons=self.weapon_catalog(),maps=self.maps,selection=self.index,skins=skins,skinIndex=self.skin_idx,
                    problems=self.errors,overrides=sorted(self.overrides),useOverrides=self.pref.get('overrides',True),message='')

    def play(self,i,console):
        check(0<=i<len(self.maps),'请刷新地图列表')
        f=self.map_files[i]
        name=self.maps[i]['name']
        selected=dict(self.overrides) if self.pref.get('overrides',True) else {}
        if f:
            selected['Maps/'+name.lower()+'.mrs']=f
        player=outfit(ROOT,self.skins[self.skin_idx],original)
        bot=None
        if name.lower()=='thunderstruck':
            suit=next((s for s in self.skins if s and s.name.lower()==TARGET),None)
            if suit:
                try:
                    bot=outfit(ROOT,suit,original,'target_')
                except Exception as err:
                    print('Bot 使用默认模型',err,flush=True)
        self.skin=combined(original,player,bot)
        self.selected=selected
        self.index=i
        self.save(map=f.name if f else '')
        return dict(name=name,console=console)

    def post(self,msg):
        cmd,_,val=msg.partition(':')
        if cmd=='refresh':
            self.refresh()
            return self.catalog()
        if cmd=='weapon':
            w=json.loads(val)
            check(w['id'] in ['auto','stock','r99']+[f.name for f in self.weapons])
            check(w['axis'] in range(7) and w['roll'] in range(4) and w['scale'] in range(65,126))
            profiles=self.weapon_catalog()['profiles']
            if w['id'].lower().endswith('.glb'):
                profiles[w['id']]=w
            self.save(weapon=w,weaponFits=profiles)
            self.weapon=w
            return self.weapon_catalog()
        if cmd=='skin':
            i=int(val)
            check(0<=i<len(self.skins))
            f=self.skins[i]
            outfit(ROOT,f,original)
            self.skin_idx=i
            self.save(skin=f.name if f else '')
        elif cmd in ('play','console'):
            return self.play(int(val),cmd=='console')
        elif cmd=='settings':
            opts=json.loads(val)
            check(isinstance(opts,dict) and len(val)<16384)
            self.save(settings=opts)
        elif cmd=='overrides':
            self.save(overrides=val=='on')
        elif cmd=='reset-photo':
            PHOTO.unlink(missing_ok=True)
        elif cmd in ('root','maps','skins','weapons'):
            folder={'root':ROOT,'maps':ROOT/'Maps','skins':ROOT/'Skins','weapons':ROOT/'Weapons'}[cmd]
            check(folder.resolve()==folder)
            folder.mkdir(exist_ok=True)
            if os.name=='nt':
                os.startfile(str(folder))
        else:
            raise ValueError('不支持的操作')
        return {}

    def read(self,path):
        if path=='/weapon-base.mrs':
            return bounded(ROOT,self.overrides[WEAPON]),'application/octet-stream'
        if path.startswith('/weapon-file/'):
            i=int(Path(path).stem)
            check(0<=i<len(self.weapons))
            return bounded(ROOT,self.weapons[i],32*M),'application/octet-stream'
        if path=='/catalog':
            with LOCK:
                self.refresh()
                return json.dumps(self.catalog()).encode(),'application/json'
        if path=='/wallpaper.jpg' and PHOTO.is_file():
            return PHOTO.read_bytes(),'image/jpeg'
        if path in self.previews:
            f=self.previews[path]
            return bounded(ROOT,f,24*M),MIME[f.suffix.lower()]
        if path.startswith('/game-data/'):
            key=path[11:]
            if key==WEAPON and self.weapon['id']!='auto':
                data=(original(key) if self.weapon['id']=='stock' or key not in self.overrides
                      else bounded(ROOT,self.overrides[key]))
            elif key==BASE and self.skin:
                data=self.skin
            elif key in self.selected:
                data=bounded(ROOT,self.selected[key])
            elif key in self.assets:
                data=original(key)
            else:
                raise KeyError(key)
            return data,MIME.get(Path(key).suffix,'application/octet-stream')
        if path=='/session.js':
            opts=dict(self.pref.get('settings',{}),wallpaper=PHOTO.is_file(),rateAvailable=True)
            s='window.localSettings='+json.dumps(opts)+';window.gunzSession='+json.dumps(TOKEN)+';'
            s+='window.localWeapons='+json.dumps(self.weapon_catalog())+';'
            s+='window.localMistMask='+json.dumps(mist_mask())+';'
            return s.encode(),MIME['.js']
        file=self.static[path]
        data=file.read_bytes()
        if file.suffix=='.html':
            s=data.decode('utf8').replace('LOBBY_POLICY',POLICY.split('; frame-ancestors')[0])
            s=s.replace('⌘ L','F3').replace('⌘ R','F5').replace('⌘R','F5')
            s=s.replace('</head>','<script defer src="/weapons.js"></script><script src="/session.js"></script><script src="/windows.js"></script>'
                        '<link rel="stylesheet" href="/settings.css"><script src="/settings.js"></script></head>',1)
            data=s.encode()
        return data,MIME[file.suffix.lower()]

class GameServer(http.server.ThreadingHTTPServer):
    # The browser requests the engine, settings and styles concurrently on map load.
    request_queue_size=32

class Handler(http.server.BaseHTTPRequestHandler):
    def send(self,data,mime='text/plain; charset=utf-8',status=200):
        self.send_response(status)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(data)))
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Security-Policy',POLICY)
        self.send_header('Cross-Origin-Resource-Policy','same-origin')
        self.send_header('X-Content-Type-Options','nosniff')
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError,ConnectionResetError):
            pass

    def valid(self):
        return (self.headers.get('Host')==self.server.host and
                self.headers.get('Sec-Fetch-Site','none') in ('same-origin','none'))
    def do_GET(self):
        global LAST
        if not self.valid():
            return self.send(b'Forbidden',status=403)
        path=unquote(urlsplit(self.path).path)
        if path=='/favicon.ico':
            return self.send(b'',status=204)
        try:
            LAST=time.monotonic()
            data,mime=self.server.game.read(path)
            self.send(data,mime)
        except KeyError:
            self.send(b'Not found',status=404)
        except Exception as e:
            print(path,e,flush=True)
            self.send(b'Asset read failed',status=500)

    def do_POST(self):
        global LAST
        if (not self.valid() or self.headers.get('Origin')!='http://'+self.server.host
            or self.headers.get('X-GunZ-Session')!=TOKEN or self.path not in ('/host','/photo','/alive','/weapon-import')):
            return self.send(b'Forbidden',status=403)
        LAST=time.monotonic()
        if self.path=='/alive':
            return self.send(b'',status=204)
        try:
            n=int(self.headers.get('Content-Length','0'))
            check(0<n<=(32*M if self.path=='/weapon-import' else 8*M if self.path=='/photo' else 32768))
            self.connection.settimeout(15)
            data=self.rfile.read(n)
            with LOCK:
                if self.path=='/weapon-import':
                    check(len(data)==n)
                    result=self.server.game.import_weapon(unquote(self.headers['X-Weapon-Name']),data)
                elif self.path=='/photo':
                    check(data.startswith(b'\xff\xd8') and data.endswith(b'\xff\xd9'))
                    store(PHOTO,data)
                    result={}
                else:
                    result=self.server.game.post(data.decode('utf8'))
            self.send(json.dumps(result).encode(),'application/json')
        except Exception as err:
            self.send(json.dumps(dict(error=str(err) or '读取失败')).encode(),'application/json',400)
    def log_message(self,*args):
        pass

def launch(url):
    if os.name=='nt':
        for browser in ('Microsoft/Edge/Application/msedge.exe','Google/Chrome/Application/chrome.exe'):
            for var in ('ProgramFiles(x86)','ProgramFiles','LOCALAPPDATA'):
                if os.environ.get(var):
                    exe=Path(os.environ[var])/browser
                    if exe.is_file():
                        subprocess.Popen([str(exe),'--app='+url])
                        return
    webbrowser.open(url)

def main():
    global LAST
    game=Game()
    with GameServer(('127.0.0.1',0),Handler) as server:
        server.host='127.0.0.1:'+str(server.server_port)
        server.game=game
        url='http://'+server.host+'/Lobby.html'
        print('GunZ  ·  Windows  ·  '+url,flush=True)
        print('请保留此窗口。游戏关闭后一段时间会自动退出，按 Ctrl+C 可立即停止。',flush=True)
        if '--no-open' not in sys.argv:
            launch(url)
        server.timeout=2
        while time.monotonic()-LAST<150 or '--no-open' in sys.argv:
            server.handle_request()

if __name__=='__main__':
    try:
        main()
    except KeyboardInterrupt:
        pass
    except Exception as e:
        print('启动失败，请检查游戏文件。',e)
        raise
