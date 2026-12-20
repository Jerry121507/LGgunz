import { chromium } from 'playwright-core';
import assert from 'node:assert/strict';
import { spawn, execFileSync } from 'node:child_process';
import fs from 'node:fs';
import { once } from 'node:events';

let launcher;
async function start(dir) {
  launcher = spawn('cmd.exe', ['/d','/c','call "Start GunZ Windows.cmd"'], {
    cwd: dir, stdio: ['ignore','pipe','inherit'], windowsHide: true, windowsVerbatimArguments: true
  });
  const url = new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(Error('Launcher timeout')), 40000);
    let output = '';
    launcher.stdout.on('data', chunk => {
      process.stdout.write(chunk);
      output += chunk;
      const match = output.match(/http:\/\/127\.0\.0\.1:\d+\/Lobby\.html/);
      if (match) { clearTimeout(timer); resolve(match[0]); }
    });
    once(launcher,'exit').then(([code]) => {
      clearTimeout(timer);
      reject(Error('Launcher exited: '+code));
    });
  });
  return url;
}

let browser, page;
try {
  const url = process.env.SMOKE_URL || await start(process.argv[2]);
  browser = await chromium.launch({
    channel:'chrome', headless:true,
    args:['--enable-unsafe-swiftshader','--use-angle=swiftshader','--disable-background-timer-throttling']
  });
  page = await browser.newPage({viewport:{width:960,height:600}});
  page.setDefaultTimeout(45000);
  const errors = [];
  page.on('pageerror', e => { console.error(e.message); errors.push(e.message); });
  page.on('response', r => { if (!r.ok()) console.log(r.status(), r.url()); });
  const click = selector => page.locator(selector).click();
  await page.goto(url);
  await click('#maps button:has-text("Thunderstruck")');
  await click('#skin');
  await click('#skinList button:has-text("沙耶")');
  await page.waitForSelector('#dialog',{state:'hidden'});
  await click('#options');
  await click('[data-tab=view]');
  await click('[data-view=first]');
  await page.locator('#gz-centerShot').check();
  await click('[data-tab=video]');
  await click('[data-status=hp]');
  await click('[data-tab=console]');
  await click('#gz-start-console');
  await page.waitForURL(/map=Thunderstruck/);
  await page.waitForSelector('#gz-options[open] #gz-command',{timeout:90000});
  assert.equal(await page.evaluate(()=>Module._PracticeGet(4)),1);
  console.log('Thunderstruck ready, bot enabled');
  for (const cmd of ['bot here','bot speed 0','aim body','ammo on','lighting gun']) {
    await page.fill('#gz-command',cmd);
    await click('#gz-run');
  }
  await click('#gz-done');
  await page.waitForSelector('#gz-health svg');
  await page.mouse.click(480,300);
  await page.waitForFunction(()=>!!document.pointerLockElement);
  await page.mouse.down();
  await page.waitForSelector('#gz-laser',{state:'visible'});
  await page.waitForFunction(()=>Module._PracticeGet(7)>0);
  console.log('Hit registered; HP:',await page.getAttribute('#gz-health','data-amount'));
  await page.screenshot({path:'Thunderstruck.png'});
  await page.mouse.up();
  await page.waitForSelector('#gz-laser',{state:'hidden'});
  await page.keyboard.press('F2');
  await click('#gz-lobby');
  await click('#lg-mode');
  await page.waitForSelector('#lg-panel[open]',{timeout:90000});
  await click('#lg-go');
  await page.waitForFunction(()=>Module._PracticeGet(30)===3);
  assert.ok(await page.evaluate(()=>Module._PracticeGet(31)>0));
  console.log('LG challenge started');
  await page.keyboard.press('F3');
  await click('#maps button:has-text("Town")');
  await click('#play');
  await page.waitForURL(/map=Town/);
  await page.waitForFunction(()=>window.Module?._PracticeGet?.(1)>0,null,{timeout:90000});
  await page.waitForSelector('#gz-health svg');
  assert.equal(await page.evaluate(()=>Module._PracticeGet(4)),-1);
  assert.ok(await page.evaluate(()=>gunzPrefs.firstPerson && gunzPrefs.centerShot && gunzPrefs.healthOnly));
  await page.screenshot({path:'Town.png'});
  assert.deepEqual(errors,[]);
  console.log('Town ready, settings persisted. Both maps passed.');
} catch (e) {
  if (page) await page.screenshot({path:'failure.png',timeout:5000}).catch(()=>{});
  throw e;
} finally {
  await browser?.close();
  if (launcher && launcher.exitCode===null)
    execFileSync('taskkill',['/PID',String(launcher.pid),'/T','/F']);
}
