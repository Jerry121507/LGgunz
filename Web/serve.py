"""Loopback preview of the exported site only. No desktop host or game API."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import argparse
from pathlib import Path
import threading
import urllib.request
import webbrowser

SITE = Path(__file__).resolve().parent / 'dist'

class Preview(SimpleHTTPRequestHandler):
    extensions_map = dict(SimpleHTTPRequestHandler.extensions_map,
                          **{'.wasm':'application/wasm', '.webmanifest':'application/manifest+json'})
    def end_headers(self):
        self.send_header('Cache-Control', 'no-cache')
        self.send_header('X-Content-Type-Options', 'nosniff')
        super().end_headers()

    def list_directory(self,path):
        self.send_error(404)

    def log_message(self, *args):
        pass

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--port',type=int,default=8145)
    parser.add_argument('--open',action='store_true')
    args = parser.parse_args()
    if not (SITE/'index.html').is_file():
        raise SystemExit('请先运行 python3 Web/build.py')
    url = 'http://127.0.0.1:%d/' % args.port
    try:
        http = ThreadingHTTPServer(('127.0.0.1',args.port),partial(Preview,directory=str(SITE)))
    except OSError:
        with urllib.request.urlopen(url+'catalog.js',timeout=2) as res:
            if res.read(17) != b'window.LGCatalog=':
                raise
        if args.open:
            webbrowser.open(url)
        raise SystemExit('LGgunz 已在运行 ' + url)
    with http:
        print('LGgunz · '+url+'   按 Ctrl+C 停止预览',flush=True)
        if args.open:
            threading.Timer(.25,webbrowser.open,args=(url,)).start()
        try:
            http.serve_forever()
        except KeyboardInterrupt:
            pass
