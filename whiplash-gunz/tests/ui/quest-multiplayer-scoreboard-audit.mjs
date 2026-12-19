import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';
import { loginWithPassword } from './login-harness.mjs';

const here = new URL('.', import.meta.url).pathname;
const buildDir = resolve(process.env.GUNZ_BUILD_DIR || `${here}/../../build`);
const artifacts = resolve(process.env.GUNZ_UI_ARTIFACT_DIR || `${here}/artifacts/quest-multiplayer`);
const cache = resolve(process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`);
const chrome = process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH || '/home/node/.cache/ms-playwright/chromium-1234/chrome-linux/chrome';
const hostId = process.env.GUNZ_TEST_ID;
const hostPassword = process.env.GUNZ_TEST_PASSWORD;
const guestId = process.env.GUNZ_TDM_TEST_ID;
const guestPassword = process.env.GUNZ_TDM_TEST_PASSWORD;
const prefix = 'https://gunz.sigr.io/game-data/';

function safe(root, path) {
    const file = resolve(root, `.${decodeURIComponent(path)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid path');
    return file;
}
async function asset(url) {
    const path = safe(cache, new URL(url).pathname.slice('/game-data'.length));
    if (existsSync(path)) return readFile(path);
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Asset fetch failed: ${url}`);
    const body = Buffer.from(await response.arrayBuffer());
    await mkdir(dirname(path), { recursive: true });
    await writeFile(`${path}.tmp`, body); await rename(`${path}.tmp`, path);
    return body;
}
async function serve(root) {
    const server = createServer(async (request, response) => {
        try {
            const path = new URL(request.url, 'http://127.0.0.1').pathname;
            const file = safe(root, path === '/' ? '/GunzWasm.html' : path);
            const type = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' }[extname(file)] || 'application/octet-stream';
            response.writeHead(200, { 'content-type': type }); response.end(await readFile(file));
        } catch { response.writeHead(404); response.end(); }
    });
    await new Promise((done) => server.listen(0, '127.0.0.1', done));
    return { server, url: `http://127.0.0.1:${server.address().port}/GunzWasm.html` };
}
async function state(page) { return page.evaluate(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))); }
async function wait(page, fn, timeout = 120000) {
    await page.waitForFunction((source) => Function('s', `return (${source})(s);`)(JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))), fn.toString(), { timeout });
}
async function call(page, name, types = [], args = []) { await page.evaluate(([n, t, a]) => Module.ccall(n, null, t, a), [name, types, args]); }
async function login(page, id, password, url) {
    await page.goto(`${url}?server_mode=websocket&ws_server=ws://localhost:6032`, { waitUntil: 'domcontentloaded', timeout: 60000 });
    await page.locator('#launch-btn').click();
    await page.waitForFunction(() => window.Module?.calledRun && typeof Module.ccall === 'function', null, { timeout: 120000 });
    await wait(page, (s) => s.ready);
    await loginWithPassword(page, id, password);
    await wait(page, (s) => s.state === 7, 60000);
    await wait(page, (s) => s.characterSelectionReady && s.selectedCharacterLoaded, 180000);
    await call(page, 'WasmUiTestSelectCurrentCharacter');
    await wait(page, (s) => s.state === 4, 60000);
}

if (!hostId || !hostPassword || !guestId || !guestPassword) throw new Error('Set both test accounts.');
if (!existsSync(resolve(buildDir, 'GunzWasm.html'))) throw new Error('Build missing.');
await mkdir(artifacts, { recursive: true }); await mkdir(cache, { recursive: true });
const { server, url } = await serve(buildDir);
let browser;
const captures = [];
try {
    browser = await chromium.launch({ headless: true, executablePath: chrome, args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding'] });
    const context = await browser.newContext({ viewport: { width: 1920, height: 1080 } });
    const host = await context.newPage();
    await host.route(`${prefix}**`, async (route) => route.fulfill({ status: 200, body: await asset(route.request().url()), headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } }));
    console.log('Logging in host'); await login(host, hostId, hostPassword, url);
    await call(host, 'WasmUiTestCreateStage'); await wait(host, (s) => s.state === 5, 60000);
    await call(host, 'WasmUiTestSetQuestStage'); await wait(host, (s) => s.stageGameType === 7, 30000);
    const hostState = await state(host);
    const guestContext = await browser.newContext({ viewport: { width: 1280, height: 720 } });
    const guest = await guestContext.newPage();
    await guest.route(`${prefix}**`, async (route) => route.fulfill({ status: 200, body: await asset(route.request().url()), headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } }));
    console.log('Joining Quest guest'); await login(guest, guestId, guestPassword, url);
    await call(guest, 'WasmUiTestJoinStage', ['number', 'number'], [hostState.stageUidHigh, hostState.stageUidLow]);
    await wait(guest, (s) => s.state === 5, 60000);
    await call(guest, 'WasmUiTestSetReady');
    await call(host, 'WasmUiTestStartStage');
    await wait(host, (s) => s.state === 1 && s.gameReady && s.matchGameType === 7, 180000);
    await call(host, 'WasmUiTestKey', ['number', 'number'], [9, 1]); await wait(host, (s) => s.scoreboardVisible, 10000);
    for (const [name, width, height] of [['4x3', 1024, 768], ['16x9', 1920, 1080], ['21x9', 2560, 1080]]) {
        await host.setViewportSize({ width, height }); await host.waitForTimeout(800);
        const path = resolve(artifacts, `quest-tab-multiplayer-${name}.png`);
        await host.screenshot({ path }); captures.push({ name, path, viewport: `${width}x${height}` });
    }
    console.log(JSON.stringify({ captures }, null, 2));
} finally {
    if (browser) await browser.close();
    await new Promise((done) => server.close(done));
    await writeFile(resolve(artifacts, 'result.json'), JSON.stringify({ captures }, null, 2));
}
