import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';
import { loginWithPassword } from './login-harness.mjs';

const here = new URL('.', import.meta.url).pathname;
const buildDir = resolve(process.env.GUNZ_BUILD_DIR || `${here}/../../build`);
const artifactDir = resolve(process.env.GUNZ_UI_ARTIFACT_DIR || `${here}/artifacts/quest`);
const assetCacheDir = resolve(process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`);
const assetPrefix = 'https://gunz.sigr.io/game-data/';
const browserPath = process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH
    || '/home/node/.cache/ms-playwright/chromium-1234/chrome-linux/chrome';
const userId = process.env.GUNZ_TEST_ID;
const password = process.env.GUNZ_TEST_PASSWORD;
const auditMode = process.env.GUNZ_QUEST_AUDIT_MODE || 'quest';

function safeFile(root, requestPath) {
    const file = resolve(root, `.${decodeURIComponent(requestPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid request path');
    return file;
}

async function getAsset(url) {
    const pathname = new URL(url).pathname;
    if (!pathname.startsWith('/game-data/')) throw new Error(`Unexpected asset URL: ${url}`);
    const path = safeFile(assetCacheDir, pathname.slice('/game-data'.length));
    if (existsSync(path)) return readFile(path);
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Asset fetch failed (${response.status}): ${url}`);
    const body = Buffer.from(await response.arrayBuffer());
    await mkdir(dirname(path), { recursive: true });
    await writeFile(`${path}.tmp`, body);
    await rename(`${path}.tmp`, path);
    return body;
}

async function serveBuild(root) {
    const server = createServer(async (request, response) => {
        try {
            const pathname = new URL(request.url, 'http://127.0.0.1').pathname;
            const body = await readFile(safeFile(root, pathname === '/' ? '/GunzWasm.html' : pathname));
            const type = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm' }[extname(pathname)] || 'application/octet-stream';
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

async function waitForRuntime(page) {
    await page.waitForFunction(() => window.Module?.calledRun && typeof Module.ccall === 'function', null, { timeout: 120_000 });
}

async function status(page) {
    return page.evaluate(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')));
}

async function waitFor(page, predicate, timeout = 60_000) {
    await page.waitForFunction((source) => {
        try {
            return Function('status', `return (${source})(status);`)(JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')));
        } catch {
            return false;
        }
    }, predicate.toString(), { timeout });
}

async function hook(page, name, types = [], values = []) {
    await page.evaluate(([functionName, argTypes, args]) => Module.ccall(functionName, null, argTypes, args), [name, types, values]);
}

async function capture(page, label, captures, delay = 0) {
    if (delay) await page.waitForTimeout(delay);
    const current = await status(page);
    const viewport = page.viewportSize();
    const path = resolve(artifactDir, `${label}.png`);
    await page.screenshot({ path });
    captures.push({ label, path, viewport: `${viewport.width}x${viewport.height}`, state: current.state, matchGameType: current.matchGameType });
}

if (!userId || !password) throw new Error('Set GUNZ_TEST_ID and GUNZ_TEST_PASSWORD.');
if (!['quest', 'effects', 'stage'].includes(auditMode)) throw new Error('GUNZ_QUEST_AUDIT_MODE must be quest, effects, or stage.');
if (!existsSync(resolve(buildDir, 'GunzWasm.html'))) throw new Error(`Client build not found: ${buildDir}`);
if (!existsSync(browserPath)) throw new Error(`Chromium not found: ${browserPath}`);

const captures = [];
await mkdir(artifactDir, { recursive: true });
await mkdir(assetCacheDir, { recursive: true });
const { server, url } = await serveBuild(buildDir);
let browser;
try {
    browser = await chromium.launch({ headless: true, executablePath: browserPath, args: [
        '--use-angle=swiftshader', '--enable-unsafe-swiftshader',
        '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding',
    ] });
    const page = await (await browser.newContext({ viewport: { width: 1920, height: 1080 } })).newPage();
    page.on('pageerror', (error) => console.log(`[page:error] ${error.message}`));
    await page.route(`${assetPrefix}**`, async (route) => {
        const body = await getAsset(route.request().url());
        await route.fulfill({ status: 200, body, headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } });
    });
    await page.goto(`${url}?server_mode=websocket&ws_server=ws://127.0.0.1:6032`, { waitUntil: 'domcontentloaded', timeout: 60_000 });
    await page.locator('#launch-btn').click();
    console.log('Waiting for client runtime');
    await waitForRuntime(page);
    await waitFor(page, (current) => current.ready, 120_000);

    console.log('Logging in');
    await loginWithPassword(page, userId, password);
    await waitFor(page, (current) => current.state === 7, 60_000);
    await waitFor(page, (current) => current.characterSelectionReady && current.selectedCharacterLoaded, 180_000);
    await hook(page, 'WasmUiTestSelectCurrentCharacter');
    await waitFor(page, (current) => current.state === 4, 60_000);

    // The test hooks replace only lobby/stage setup. All gameplay rendering
    // remains the normal Quest pipeline once the server starts the stage.
    console.log('Creating Quest stage');
    await hook(page, 'WasmUiTestCreateStage');
    await waitFor(page, (current) => current.state === 5, 60_000);
    await hook(page, 'WasmUiTestSetQuestStage');
    await waitFor(page, (current) => current.stageGameType === 7, 30_000);
    if (auditMode === 'stage') {
        await hook(page, 'WasmUiTestSelectQuestStageItem');
        await capture(page, 'quest-stage-items-16x9', captures, 500);
        await page.setViewportSize({ width: 2560, height: 1080 });
        await capture(page, 'quest-stage-items-21x9', captures, 500);
        await page.setViewportSize({ width: 480, height: 900 });
        await capture(page, 'quest-stage-items-portrait', captures, 500);
    } else {
    await page.waitForTimeout(500);
    await hook(page, 'WasmUiTestStartStage');
    console.log('Waiting for Quest match');
    await capture(page, 'quest-loading-tips-16x9', captures, 500);
    await waitFor(page, (current) => current.state === 1 && current.gameReady && current.matchGameType === 7, 180_000);

    if (auditMode === 'effects') {
        console.log('Capturing focused screen effects');
        const effects = ['round-start', 'combo', 'win', 'lose', 'reload', 'empty', 'boss-hp'];
        for (const [index, name] of effects.entries()) {
            await hook(page, 'WasmUiTestShowScreenEffect', ['number'], [index]);
            await capture(page, `screen-effect-${name}-16x9`, captures, 500);
        }
        await page.setViewportSize({ width: 2560, height: 1080 });
        await hook(page, 'WasmUiTestShowScreenEffect', ['number'], [0]);
        await capture(page, 'screen-effect-round-start-21x9', captures, 500);
        await hook(page, 'WasmUiTestShowScreenEffect', ['number'], [6]);
        await capture(page, 'screen-effect-boss-hp-21x9', captures, 500);
        await page.setViewportSize({ width: 480, height: 900 });
        await hook(page, 'WasmUiTestShowScreenEffect', ['number'], [0]);
        await capture(page, 'screen-effect-round-start-portrait', captures, 500);
        await hook(page, 'WasmUiTestShowScreenEffect', ['number'], [6]);
        await capture(page, 'screen-effect-boss-hp-portrait', captures, 500);
    } else {
    console.log('Capturing Quest HUD');
    await hook(page, 'WasmUiTestSetQuestHpAp', ['number', 'number'], [60, 35]);
    await page.waitForTimeout(250);
    await hook(page, 'WasmUiTestShowQuestKo', ['number'], [20]);
    await capture(page, 'quest-ko-initial-16x9', captures, 1_000);
    await capture(page, 'quest-ko-persistent-16x9', captures, 3_000);
    await page.evaluate(() => Module.ccall('WasmUiTestKey', null, ['number', 'number'], [9, 1]));
    await waitFor(page, (current) => current.scoreboardVisible, 10_000);
    await hook(page, 'WasmUiTestSetQuestHpAp', ['number', 'number'], [60, 35]);
    await capture(page, 'quest-tab-16x9', captures);
    await page.setViewportSize({ width: 1024, height: 768 });
    await page.waitForTimeout(500);
    await capture(page, 'quest-tab-4x3', captures);
    await page.setViewportSize({ width: 768, height: 1024 });
    await page.waitForTimeout(500);
    await capture(page, 'quest-tab-ipad-portrait', captures);
    await page.setViewportSize({ width: 834, height: 1194 });
    await page.waitForTimeout(500);
    await capture(page, 'quest-tab-ipad-pro-portrait', captures);
    await page.setViewportSize({ width: 2560, height: 1080 });
    await page.waitForTimeout(500);
    await capture(page, 'quest-tab-21x9', captures);
    await page.evaluate(() => Module.ccall('WasmUiTestKey', null, ['number', 'number'], [9, 0]));
    await waitFor(page, (current) => !current.scoreboardVisible, 10_000);

    await page.setViewportSize({ width: 2560, height: 1080 });
    await page.waitForTimeout(1_000);
    await hook(page, 'WasmUiTestShowQuestKo', ['number'], [20]);
    await capture(page, 'quest-ko-persistent-21x9', captures, 3_000);
    }
    }
    console.log(JSON.stringify({ captures }, null, 2));
} finally {
    if (browser) await browser.close();
    await new Promise((done) => server.close(done));
    await writeFile(resolve(artifactDir, 'result.json'), JSON.stringify({ captures }, null, 2));
}
