import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';
import { loginWithPassword } from './login-harness.mjs';

const here = new URL('.', import.meta.url).pathname;
const build = resolve(process.env.GUNZ_BUILD_DIR || `${here}/../../build`);
const artifacts = resolve(process.env.GUNZ_UI_ARTIFACT_DIR || `${here}/artifacts/duel-observer`);
const cache = resolve(process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`);
const hostId = process.env.GUNZ_TEST_ID;
const hostPassword = process.env.GUNZ_TEST_PASSWORD;
const guestId = process.env.GUNZ_TDM_TEST_ID;
const guestPassword = process.env.GUNZ_TDM_TEST_PASSWORD;
const chrome = process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH || '/home/node/.cache/ms-playwright/chromium-1234/chrome-linux/chrome';
const assetPrefix = 'https://gunz.sigr.io/game-data/';

function fileUnder(root, path) {
    const file = resolve(root, `.${decodeURIComponent(path)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid path');
    return file;
}
async function cachedAsset(url) {
    const file = fileUnder(cache, new URL(url).pathname.slice('/game-data'.length));
    if (existsSync(file)) return readFile(file);
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Asset fetch failed: ${url}`);
    const body = Buffer.from(await response.arrayBuffer());
    await mkdir(dirname(file), { recursive: true });
    await writeFile(`${file}.tmp`, body); await rename(`${file}.tmp`, file);
    return body;
}
async function staticServer() {
    const server = createServer(async (request, response) => {
        try {
            const path = new URL(request.url, 'http://127.0.0.1').pathname;
            const file = fileUnder(build, path === '/' ? '/GunzWasm.html' : path);
            const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
            response.writeHead(200, { 'content-type': types[extname(file)] || 'application/octet-stream' });
            response.end(await readFile(file));
        } catch { response.writeHead(404); response.end(); }
    });
    await new Promise((done) => server.listen(0, '127.0.0.1', done));
    return { server, url: `http://127.0.0.1:${server.address().port}/GunzWasm.html` };
}
async function state(page) { return page.evaluate(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))); }
async function wait(page, predicate, timeout = 120000) {
    await page.waitForFunction((source) => Function('s', `return (${source})(s);`)(JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))), predicate.toString(), { timeout });
}
async function hook(page, name, types = [], args = []) { await page.evaluate(([n, t, a]) => Module.ccall(n, null, t, a), [name, types, args]); }
async function login(page, id, password, url) {
    await page.goto(`${url}?server_mode=websocket&ws_server=ws://localhost:6032`, { waitUntil: 'domcontentloaded', timeout: 60000 });
    await page.locator('#launch-btn').click();
    await page.waitForFunction(() => window.Module?.calledRun && typeof Module.ccall === 'function', null, { timeout: 120000 });
    await wait(page, (s) => s.ready);
    await loginWithPassword(page, id, password);
    await wait(page, (s) => s.state === 7, 60000);
    await wait(page, (s) => s.characterSelectionReady && s.selectedCharacterLoaded, 180000);
    await hook(page, 'WasmUiTestSelectCurrentCharacter');
    await wait(page, (s) => s.state === 4, 60000);
}

if (!hostId || !hostPassword || !guestId || !guestPassword) throw new Error('Set host and guest test credentials.');
if (!existsSync(resolve(build, 'GunzWasm.html'))) throw new Error('Build missing.');
await mkdir(artifacts, { recursive: true }); await mkdir(cache, { recursive: true });
const { server, url } = await staticServer();
let browser;
const captures = [];
try {
    browser = await chromium.launch({ headless: true, executablePath: chrome, args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding'] });
    const host = await (await browser.newContext({ viewport: { width: 1920, height: 1080 } })).newPage();
    await host.route(`${assetPrefix}**`, async (route) => route.fulfill({ status: 200, body: await cachedAsset(route.request().url()), headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } }));
    console.log('Logging in Duel host'); await login(host, hostId, hostPassword, url);
    await hook(host, 'WasmUiTestCreateStage'); await wait(host, (s) => s.state === 5, 60000);
    await hook(host, 'WasmUiTestSetDuelStage'); await wait(host, (s) => s.stageGameType === 10, 30000);
    const hostState = await state(host);
    const guest = await (await browser.newContext({ viewport: { width: 1280, height: 720 } })).newPage();
    await guest.route(`${assetPrefix}**`, async (route) => route.fulfill({ status: 200, body: await cachedAsset(route.request().url()), headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } }));
    console.log('Joining Duel guest'); await login(guest, guestId, guestPassword, url);
    await hook(guest, 'WasmUiTestJoinStage', ['number', 'number'], [hostState.stageUidHigh, hostState.stageUidLow]);
    await wait(guest, (s) => s.state === 5, 60000);
    await hook(host, 'WasmUiTestSetReady'); await hook(guest, 'WasmUiTestSetReady');
    await host.waitForTimeout(1000);
    await hook(host, 'WasmUiTestStartStage');
    await host.waitForTimeout(2_000);
    console.log('Duel host after start', await state(host));
    console.log('Duel guest after start', await state(guest));
    await wait(host, (s) => s.state === 1 && s.gameReady && s.matchGameType === 10, 180000);
    await wait(guest, (s) => s.state === 1 && s.gameReady && s.matchGameType === 10, 180000);
    await host.waitForFunction(() => (Module.ccall('WasmUiTestGetDuelObserverStatus', 'number') & 48) === 48, null, { timeout: 30000 });
    let observerStatus = 0;
    for (let attempt = 0; attempt < 20; attempt += 1) {
        await hook(host, 'WasmUiTestEnableObserver');
        await host.waitForTimeout(500);
        observerStatus = await host.evaluate(() => Module.ccall('WasmUiTestGetDuelObserverStatus', 'number'));
        if ((observerStatus & 9) === 9) break;
    }
    if ((observerStatus & 9) !== 9) throw new Error(`Duel observer did not acquire a target (status=${observerStatus})`);
    console.log(`Duel observer status=${observerStatus}`);
    for (const [name, width, height] of [['4x3', 1024, 768], ['16x9', 1920, 1080], ['portrait', 768, 1024]]) {
        await host.setViewportSize({ width, height }); await host.waitForTimeout(800);
        const path = resolve(artifacts, `duel-observer-${name}.png`);
        await host.screenshot({ path }); captures.push({ name, path, viewport: `${width}x${height}` });
    }
    console.log(JSON.stringify({ captures }, null, 2));
} finally {
    if (browser) await browser.close();
    await new Promise((done) => server.close(done));
    await writeFile(resolve(artifacts, 'result.json'), JSON.stringify({ captures }, null, 2));
}
