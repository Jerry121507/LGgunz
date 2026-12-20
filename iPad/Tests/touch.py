"""Simulated simultaneous iPad touches, external HID input and cancellation."""
from pathlib import Path
from playwright.sync_api import sync_playwright
site = Path(__file__).resolve().parents[1]/'build/Site'
with sync_playwright() as pw:
    browser=pw.chromium.launch(channel='chrome')
    page=browser.new_page(viewport=dict(width=1024,height=768),is_mobile=True,has_touch=True)
    page.set_default_timeout(3000)
    errors=[]
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.set_content("""<meta name="viewport" content="width=device-width,initial-scale=1">
        <style>body{background:#62605b;overflow:hidden}canvas{position:absolute;inset:0}</style>
        <div id="canvas-container"><canvas id="canvas" tabindex="0" width="1024" height="768"></canvas></div>""")
    page.add_style_tag(path=site/'settings.css')
    page.add_style_tag(path=site/'pad.css')
    page.evaluate("""() => {
        window.events=[];
        window.webkit={messageHandlers:{gameHost:{postMessage:v=>{if(v==='capture')setGameCapture(true);if(v==='release')setGameCapture(false)}}}};
        for (const type of ['keydown','keyup','mousedown','mouseup','mousemove','wheel'])
            document.addEventListener(type,e=>events.push([type,e.code??e.button,e.movementX||0]),true);
    }""")
    for f in ('host.js','settings.js','pad.js'):
        page.add_script_tag(path=site/f)
    page.evaluate("document.dispatchEvent(new Event('DOMContentLoaded'));padReady()")
    session=page.context.new_cdp_session(page)
    def center(css,idx):
        r=page.locator(css).bounding_box()
        assert r and r['width']>=40 and r['height']>=40,css
        return dict(x=r['x']+r['width']/2,y=r['y']+r['height']/2,id=idx)
    def touch(kind, *points):
        session.send('Input.dispatchTouchEvent',dict(type='touch'+kind,touchPoints=list(points)))
    stick=center('#pad-stick',1)
    fire=center('[data-action=UseWeapon]',2)
    jump=center('[data-action=Jump]',3)
    touch('Start',stick)
    stick['y']-=44
    touch('Move',stick)
    touch('Start',stick,fire)
    fire['x']+=25
    touch('Move',stick,fire)
    touch('Start',stick,fire,jump)
    page.wait_for_timeout(120)
    page.screenshot(path=site.parent/'controls.png')
    touch('Cancel')
    page.wait_for_timeout(100)
    actions=page.evaluate("events")
    for event,code in [('keydown','KeyW'),('keydown','Space'),('keyup','KeyW'),('keyup','Space'),('mousedown',0),('mouseup',0)]:
        assert [event,code,0] in actions,actions
    assert any(e[0]=='mousemove' and e[2]>0 for e in actions),actions
    page.evaluate("events.length=0;padDevices(true,true);padKey(26,true);padKey(26,true);padButton(2,true);padWheel(1);padSuspend();padResume()")
    actions=page.evaluate('events')
    assert actions.count(['keydown','KeyW',0])==1 and ['keyup','KeyW',0] in actions and ['mouseup',2,0] in actions and any(a[0]=='wheel' for a in actions),actions
    page.locator('#pad-config').tap()
    page.locator('[data-tab=mouse]').tap()
    page.screenshot(path=site.parent/"settings.png")
    page.locator('#pad-show').tap()
    page.locator('#gz-done').tap()
    assert not page.locator('#pad-stick').is_visible() and page.locator('#pad-config').is_visible()
    page.locator('#pad-config').tap()
    page.locator('#pad-reset').tap()
    page.locator('#gz-done').tap()
    for w,h in [(1024,768),(1180,820),(1366,1024),(1133,744)]:
        page.set_viewport_size(dict(width=w,height=h))
        page.evaluate("document.getElementById('pad-hud').style.setProperty('--size','1.25')")
        assert page.evaluate("""() => {
            const boxes=Array.from(document.querySelectorAll('#pad-hud button,#pad-stick'),b=>b.getBoundingClientRect());
            return boxes.every((a,i)=>a.left>=0&&a.top>=0&&a.right<=innerWidth&&a.bottom<=innerHeight&&
                boxes.slice(i+1).every(b=>a.right<=b.left||b.right<=a.left||a.bottom<=b.top||b.bottom<=a.top||
                Math.hypot(a.x+a.width/2-b.x-b.width/2,a.y+a.height/2-b.y-b.height/2)>=(a.width+b.width)/2));
        }"""), (w,h)
    assert not errors,errors
    browser.close()
    print('PASS simultaneous move + fire + aim + jump, cancellation, HID, settings, four landscape sizes')
