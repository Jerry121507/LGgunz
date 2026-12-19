// Regression test for the character-select mesh-load hang.
//
// The character-select preview can request an equipment .elu before its
// archive (Model/{man,woman}_ogz.mrs, mounted as Model/*-parts.mrs) has been
// downloaded in the background. The failed load used to leave the mesh in the
// "being loaded" state, and the next request for the same mesh spun forever on
// the main thread, freezing the page (typically on entering the lobby).
//
// This scenario makes the race deterministic: the parts archives are held back
// by GUNZ_PARTS_DELAY_MS, the Cache API probe is left to miss (as on a first
// visit), and the login does NOT wait for backgroundAssetsReady. It then goes
// lobby -> stage -> game -> leave battle and fails if the main thread stops
// answering (page.evaluate unanswered for 3 x 5 s) or a state is not reached.
// Rendering is switched to null-draw right after ready; no screenshots.
//
// Needs a GUNZ_UI_TEST_HARNESS=ON build, an isolated MatchServer and a test
// account whose character wears parts from the parts archives:
//   GUNZ_TEST_ID=... GUNZ_TEST_PASSWORD=... npm run mesh-load-race
// Env: GUNZ_BUILD_DIR, GUNZ_WS_SERVER (default ws://127.0.0.1:6032),
//      GUNZ_PARTS_DELAY_MS (default 45000), GUNZ_ASSET_CACHE_DIR,
//      GUNZ_UI_ARTIFACT_DIR, PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH.

import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const here = new URL('.', import.meta.url).pathname;
const buildDir = resolve(process.env.GUNZ_BUILD_DIR || `${here}/../../build`);
const artifactDir = resolve(process.env.GUNZ_UI_ARTIFACT_DIR || `${here}/artifacts`);
const assetCacheDir = resolve(process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`);
const wsServer = process.env.GUNZ_WS_SERVER || 'ws://127.0.0.1:6032';
const delayMs = Number(process.env.GUNZ_PARTS_DELAY_MS || 45_000);
const userId = process.env.GUNZ_TEST_ID;
const password = process.env.GUNZ_TEST_PASSWORD;
const assetPrefixes = [
    ['https://gunz.sigr.io/game-data/', '/game-data'],
];
const partsArchive = /\/Model\/(wo)?man_ogz\.mrs$/;

const started = Date.now();
const elapsed = () => ((Date.now() - started) / 1000).toFixed(1);
const steps = [];
function record(name, ok = true, detail = '') {
    steps.push({ name, ok, seconds: Number(elapsed()), detail });
    console.log(`[mesh-load-race ${elapsed()}s] ${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ` ${detail}` : ''}`);
}

function safeFile(root, requestPath) {
    const file = resolve(root, `.${decodeURIComponent(requestPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid request path');
    return file;
}

async function getAsset(url, rootPath) {
    const path = safeFile(assetCacheDir, new URL(url).pathname.slice(rootPath.length));
    if (existsSync(path)) return readFile(path);
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Asset fetch failed (${response.status}): ${url}`);
    const body = Buffer.from(await response.arrayBuffer());
    await mkdir(dirname(path), { recursive: true });
    const temporary = `${path}.tmp`;
    await writeFile(temporary, body);
    await rename(temporary, path);
    return body;
}

async function serveBuild(root) {
    const server = createServer(async (request, response) => {
        try {
            const path = new URL(request.url, 'http://127.0.0.1').pathname;
            const file = safeFile(root, path === '/' ? '/GunzWasm.html' : path);
            const body = await readFile(file);
            const type = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm' }[extname(file)] || 'application/octet-stream';
            response.writeHead(200, { 'content-type': type });
            response.end(body);
        } catch {
            response.writeHead(404);
            response.end('Not found');
        }
    });
    await new Promise((done) => server.listen(0, '127.0.0.1', done));
    return { server, url: `http://127.0.0.1:${server.address().port}/GunzWasm.html` };
}

function withTimeout(promise, ms) {
    let timer;
    return Promise.race([
        promise.finally(() => clearTimeout(timer)),
        new Promise((_, reject) => { timer = setTimeout(() => reject(new Error('timeout')), ms); }),
    ]);
}

if (!userId || !password) {
    console.error('GUNZ_TEST_ID and GUNZ_TEST_PASSWORD are required.');
    process.exit(2);
}

const { server, url } = await serveBuild(buildDir);
const browser = await chromium.launch({
    headless: true,
    ...(process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH
        ? { executablePath: process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH } : { channel: 'chromium' }),
    args: ['--no-sandbox', '--use-gl=swiftshader', '--enable-unsafe-swiftshader', '--disable-gpu-sandbox',
        '--renderer-process-limit=1', '--mute-audio'],
});
const page = await (await browser.newContext({ viewport: { width: 1280, height: 720 } })).newPage();
let crashed = false;
page.on('crash', () => { crashed = true; });

for (const [prefix, rootPath] of assetPrefixes) {
    await page.route(`${prefix}**`, async (route) => {
        const assetUrl = route.request().url();
        try {
            const body = await getAsset(assetUrl, rootPath);
            if (partsArchive.test(new URL(assetUrl).pathname)) {
                await new Promise((done) => setTimeout(done, delayMs));
            }
            await route.fulfill({ status: 200, body, headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } });
        } catch {
            await route.continue().catch(() => {});
        }
    });
}

// Main-thread liveness: a frozen WASM main thread never answers page.evaluate.
let misses = 0;
async function status() {
    try {
        const current = await withTimeout(page.evaluate(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))), 5_000);
        misses = 0;
        return current;
    } catch {
        if (crashed) throw new Error('renderer crashed (Target crashed); rerun');
        if (++misses >= 3) throw new Error('page frozen: main thread did not answer for 15 s');
        return null;
    }
}
async function waitFor(name, predicate, timeout) {
    const deadline = Date.now() + timeout;
    while (Date.now() < deadline) {
        const current = await status();
        if (current && predicate(current)) return current;
        await new Promise((done) => setTimeout(done, 250));
    }
    throw new Error(`timed out waiting for ${name}`);
}
const call = (name, returnType = null, types = [], args = []) =>
    withTimeout(page.evaluate(([n, r, t, a]) => Module.ccall(n, r, t, a), [name, returnType, types, args]), 5_000);

let failure = null;
try {
    await page.goto(`${url}?server_mode=websocket&ws_server=${encodeURIComponent(wsServer)}`, { waitUntil: 'domcontentloaded' });
    await page.locator('#launch-btn').click();
    await waitFor('client ready', (s) => s.ready === true, 180_000);
    // Null-draw is only available in builds that include the bot harness.
    const nullDraw = await page.evaluate(() => typeof Module._WasmBotSetSkipRender === 'function');
    if (nullDraw) await call('WasmBotSetSkipRender', null, ['number'], [2]);
    record(nullDraw ? 'client ready, null-draw on' : 'client ready');

    // Deliberately not waiting for backgroundAssetsReady: that is the race under test.
    const loginDeadline = Date.now() + 30_000;
    while ((await call('WasmUiTestLoginWithPassword', 'number', ['string', 'string'], [userId, password])) !== 1) {
        if (Date.now() > loginDeadline) throw new Error('login hook never accepted the request');
        await new Promise((done) => setTimeout(done, 250));
    }
    const select = await waitFor('character select', (s) => s.state === 7 && s.characterSelectionReady === true, 60_000);
    if (select.backgroundAssetsReady) throw new Error('parts archives were mounted before character select; the race was not set up');
    record('character select before the parts archives were mounted');

    await waitFor('backgroundAssetsReady', (s) => s.backgroundAssetsReady === true, delayMs + 120_000);
    record('parts archives mounted, page still responsive');

    await call('WasmUiTestSelectCurrentCharacter');
    await waitFor('lobby', (s) => s.state === 4, 60_000);
    record('lobby');
    await call('WasmUiTestCreateStage');
    await waitFor('stage', (s) => s.state === 5, 30_000);
    record('stage');
    await call('WasmUiTestStartStage');
    await waitFor('game', (s) => s.state === 1 && s.gameReady === true, 240_000);
    record('game started');
    await call('WasmUiTestLeaveBattle');
    await waitFor('stage after leaving the battle', (s) => s.state === 5, 60_000);
    record('left battle');
} catch (error) {
    failure = error.message.split('\n')[0];
    record('scenario', false, failure);
}

await mkdir(artifactDir, { recursive: true });
await writeFile(resolve(artifactDir, 'mesh-load-race.json'),
    `${JSON.stringify({ ok: !failure, failure, delayMs, steps }, null, 2)}\n`);
await withTimeout(browser.close(), 15_000).catch(() => {});
server.close();
process.exit(failure ? 1 : 0);
