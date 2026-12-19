#!/usr/bin/python3
"""Local-only launch service for the standalone Town build."""
import contextlib
import hashlib
import http.server
import io
import json
import sqlite3
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote, urlsplit
from urllib.request import urlopen

base = Path(__file__).resolve().parent
root = base / 'whiplash-gunz' / 'build-release'
db = (base / 'Town.data').as_uri() + '?mode=ro&immutable=1'
game = '/GunzWasm.html?server_mode=local'
def fail(msg):
    print('启动失败：' + msg, flush=True)
    if sys.stdin.isatty() and '--no-open' not in sys.argv:
        input('按回车退出。')
    raise SystemExit(1)

try:
    manifest = json.loads((root / 'hash_manifest.json').read_text())
    static = {'/'+name:root/name for name in ['GunzWasm.html',*manifest.values()]}
    for file in static.values():
        if not file.is_file() or root not in file.resolve().parents:
            fail('缺少客户端文件 ' + file.name)
    build_id = hashlib.sha256((root/'GunzWasm.html').read_bytes())
    with contextlib.closing(sqlite3.connect(db,uri=True)) as conn:
        assets = set()
        for path, digest, content in conn.execute('select path, sha256, content from files order by path'):
            if hashlib.sha256(content).hexdigest() != digest:
                fail('Town.data 数据校验失败，出错文件为 ' + path)
            assets.add(path)
            build_id.update(digest.encode())
        if len(assets) != 22:
            fail('Town.data 数据包不完整。')
    build_id = build_id.hexdigest().encode()
except (OSError, sqlite3.Error, ValueError) as err:
    fail('请检查 Town.data 和 whiplash-gunz 文件夹。' + str(err))

class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Cross-Origin-Resource-Policy','same-origin')
        self.send_header('Content-Security-Policy',
            "default-src 'self'; connect-src 'self'; script-src 'self' 'unsafe-inline' 'wasm-unsafe-eval'; "
            "style-src 'self' 'unsafe-inline'; img-src 'self' blob: data:; media-src 'self' blob: data:; "
            "object-src 'none'; frame-ancestors 'none'; form-action 'none'; base-uri 'none'")
        super().end_headers()

    def reply(self, body, mime):
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        return io.BytesIO(body)

    def send_head(self):
        if self.headers.get('Host') != self.server.local_host:
            self.send_error(403)
            return
        path = unquote(urlsplit(self.path).path)
        if path == '/':
            self.send_response(302)
            self.send_header('Location',game)
            self.end_headers()
        elif path == '/favicon.ico':
            self.send_response(204)
            self.end_headers()
        elif path == '/build-id':
            return self.reply(build_id, 'text/plain')
        elif path in static:
            file = static[path]
            mime = {'.wasm':'application/wasm','.js':'text/javascript','.css':'text/css',
                    '.html':'text/html; charset=utf-8'}[file.suffix]
            return self.reply(file.read_bytes(),mime)
        elif path.startswith('/game-data/') and path[11:] in assets:
            name = path[11:]
            with contextlib.closing(sqlite3.connect(db,uri=True)) as conn:
                body = conn.execute('select content from files where path=?',(name,)).fetchone()[0]
            return self.reply(body,'audio/ogg' if name.endswith('.ogg') else 'application/octet-stream')
        else:
            self.send_error(404)
    def log_message(self,*args):
        pass

for port in range(8765,8780):
    host = '127.0.0.1:%d' % port
    url = 'http://' + host
    try:
        server = http.server.ThreadingHTTPServer(('127.0.0.1', port), Handler)
        server.local_host = host
        break
    except OSError:
        try:
            with urlopen(url+'/build-id',timeout=0.4) as f:
                if f.read(100) == build_id:
                    server = None
                    break
        except OSError:
            pass
else:
    fail('本机端口 8765 至 8779 均已占用。')

print('GunZ  ·  Town 单人离线版  ·  '+url+'/',flush=True)
print('本地资源校验通过，启动和游戏过程无需联网。',flush=True)
if '--no-open' not in sys.argv:
    if subprocess.call(['/usr/bin/open','-a','Google Chrome',url+game]):
        subprocess.run(['/usr/bin/open',url+game])
if server:
    print('请保留此窗口。按 Control+C 停止本地服务。',flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
