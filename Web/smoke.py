"""Exercise the actual exported game at a nested URL, including a network cut."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import tempfile
import threading
import time

from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent

class Static(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

def until(page, expression, seconds=30):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if page.evaluate(expression):
            return
        page.wait_for_timeout(150)
    raise AssertionError(expression)

def test(page, url):
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.on('response', lambda r: errors.append(r.url) if r.status >= 400 else None)
    page.goto(url)
    page.bring_to_front()
    page.click('#root')
    page.get_by_text('已可离线玩',exact=True).wait_for(timeout=90000)
    page.context.set_offline(True)
    page.goto(url)
    page.click('#skin')
    page.locator('#skinList button',has_text='沙耶').click()
    page.click('#weapon')
    gun = page.locator('#weaponList button',has_text='Lightning Gun')
    custom = gun.count() > 0
    (gun if custom else page.locator('#weaponList button',has_text='R-99')).click()
    page.click('#weaponApply')
    page.click('#options')
    page.click('[data-tab=view]')
    page.click('[data-view=first]')
    page.click('[data-tab=video]')
    page.click('[data-rate="60"]')
    page.click('#gz-done')
    page.reload()
    page.wait_for_selector('#play:enabled')
    assert page.inner_text('#skinName') == '沙耶'
    assert page.evaluate('gunzPrefs.firstPerson && gunzPrefs.frameRate===60')
    print('Offline navigation and saved settings passed')
    page.locator('#maps button',has_text='Thunderstruck').click()
    page.click('#options')
    page.click('[data-tab=console]')
    page.click('#gz-start-console')
    page.wait_for_selector('#gz-options[open] #gz-command',timeout=45000)
    assert page.evaluate('Module._PracticeGet(4)') == 1
    if custom:
        assert page.evaluate('window.weaponLoaded') == 'Lightning Gun.glb'
    for cmd in ('bot here','bot speed 0','aim body','ammo on','lighting gun'):
        page.fill('#gz-command',cmd)
        page.click('#gz-run')
    page.click('#gz-done')
    page.bring_to_front()
    page.wait_for_timeout(350)
    page.mouse.click(460,340)
    if os.getenv('VISIBLE'):
        for _ in range(3):
            page.wait_for_timeout(500)
            if page.evaluate('!!document.pointerLockElement'):
                break
            page.mouse.click(460,340)
        until(page,'!!document.pointerLockElement',3)
        print('Pointer lock acquired')
    page.mouse.down()
    until(page,'Module._PracticeGet(7)>0')
    page.mouse.up()
    page.keyboard.press('v')
    until(page,'!gunzPrefs.firstPerson')
    page.keyboard.press('F2')
    page.click('#gz-lobby')
    page.click('#lg-mode')
    page.wait_for_selector('#lg-panel[open]',timeout=45000)
    page.click('#lg-go')
    until(page,'Module._PracticeGet(30)===3')
    page.keyboard.down('d')
    page.mouse.down()
    page.wait_for_timeout(700)
    page.mouse.up()
    page.keyboard.up('d')
    assert page.evaluate('Module._PracticeGet(33)>0 && Module._PracticeGet(13)!==1286.4')
    print('Bot hits, view toggle, keyboard movement, LG start and firing passed')
    if os.getenv('FULL_ROUND'):
        until(page,'Module._PracticeGet(30)===4',85)
        page.wait_for_selector('#lg-panel[open]')
        assert page.evaluate('Module._PracticeGet(31)===0')
        page.click('#lg-back')
        print('Timed round finished')
    else:
        page.keyboard.press('F3')
    page.locator('#maps button',has_text='Town').click()
    assert not page.is_visible('#lg-mode')
    page.click('#play')
    page.wait_for_url('**/*map=Town')
    until(page,'window.Module?._PracticeGet?.(1)>0')
    assert page.evaluate('Module._PracticeGet(4)===-1 && !gunzPrefs.firstPerson')
    assert not errors, errors
    print('Town and Thunderstruck passed offline')

if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        (Path(tmp)/'LGgunz').symlink_to(HERE/'dist',target_is_directory=True)
        with ThreadingHTTPServer(('127.0.0.1',0),partial(Static,directory=tmp)) as http:
            threading.Thread(target=http.serve_forever,daemon=True).start()
            browser = pw.chromium.launch(channel='chrome',headless=not os.getenv('VISIBLE'),
                args=['--enable-unsafe-swiftshader','--disable-background-timer-throttling'])
            try:
                test(browser.new_page(no_viewport=True),'http://127.0.0.1:%s/LGgunz/' % http.server_port)
            finally:
                browser.close()
                http.shutdown()
