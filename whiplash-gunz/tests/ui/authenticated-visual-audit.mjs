import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const here = new URL('.', import.meta.url).pathname;
const buildDir = resolve(process.env.GUNZ_BUILD_DIR || `${here}/../../build`);
const artifactDir = resolve(process.env.GUNZ_UI_ARTIFACT_DIR || `${here}/artifacts`);
const assetCacheDir = resolve(process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`);
const assetPrefix = 'https://gunz.sigr.io/game-data/';
const browserPath = process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH
    || '/home/node/.cache/ms-playwright/chromium-1234/chrome-linux/chrome';
const userId = process.env.GUNZ_TEST_ID;
const password = process.env.GUNZ_TEST_PASSWORD;
const scenario = process.env.GUNZ_UI_SCENARIO || 'full';
const profile = process.env.GUNZ_UI_PROFILE || 'full';
const gameMode = process.env.GUNZ_UI_GAME_MODE || 'solo';
const createCharacterName = process.env.GUNZ_UI_CREATE_CHARACTER || '';
const exerciseTransactions = scenario === 'lobby';
const runLobbyAudit = scenario !== 'quest';
const tdmUserId = process.env.GUNZ_TDM_TEST_ID;
const tdmPassword = process.env.GUNZ_TDM_TEST_PASSWORD;
const variants = {
    standard: [1024, 768],
    ultrawide: [2560, 1080],
    portrait: [480, 900],
    widescreen: [1920, 1080],
};

function safeFile(root, requestPath) {
    const file = resolve(root, `.${decodeURIComponent(requestPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid request path');
    return file;
}

function assetCachePath(url) {
    const path = new URL(url).pathname;
    if (!path.startsWith('/game-data/')) throw new Error(`Unexpected asset URL: ${url}`);
    return safeFile(assetCacheDir, path.slice('/game-data'.length));
}

async function getAsset(url) {
    const path = assetCachePath(url);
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

async function status(page) {
    return page.evaluate(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')));
}

async function waitForState(page, expected, timeout = 30_000) {
    await page.waitForFunction((state) => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === state,
        expected, { timeout });
}

async function waitForFlag(page, flag, expected = true, timeout = 30_000) {
    await page.waitForFunction(([name, value]) => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))[name] === value,
        [flag, expected], { timeout });
}

// Use this only for intentionally test-only entry points. Normal UI controls
// continue through clickWidget so canvas scaling and hit testing are covered.
async function invokeTestHook(page, name, argTypes = [], args = []) {
    await page.evaluate(([functionName, types, values]) => Module.ccall(functionName, null, types, values),
        [name, argTypes, args]);
}

function shouldCapture(label) {
    if (scenario === 'quest') return /^(gameplay-|quest-ko)/.test(label);
    if (gameMode === 'tdm') return /^(combat-tdm|gameplay-|game-result)/.test(label);
    if (profile === 'full') return true;
    // Fast checks retain the two most failure-prone geometries and every
    // interaction/modal capture; full retains the complete aspect matrix.
    return /(?:16x9|portrait|pointer|dialog|confirm|after-|selected)/.test(label);
}

async function waitForDisplay(page) {
    await page.waitForFunction(() => {
        try {
            if (!window.Module || !Module.calledRun || typeof Module.ccall !== 'function') return false;
            const state = JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'));
            const target = window.gunzGetTargetResolution();
            const display = window.gunzGetDisplaySize();
            const rect = document.querySelector('#canvas').getBoundingClientRect();
            return state.ready && state.logicalWidth === target[0] && state.logicalHeight === target[1]
                && Math.round(rect.width) === display[0] && Math.round(rect.height) === display[1];
        } catch {
            return false;
        }
    }, null, { timeout: 120_000 });
}

async function clickWidget(page, name) {
    const rect = await page.evaluate((widgetName) => Module.ccall('WasmGetWidgetRect', 'string', ['string'], [widgetName]), name);
    if (!rect) throw new Error(`Widget not available: ${name}`);
    const [x, y, width, height] = rect.split(',').map(Number);
    if (width <= 1 || height <= 1) throw new Error(`Widget has no clickable area: ${name} (${rect})`);
    const point = await page.evaluate(([widgetX, widgetY, widgetWidth, widgetHeight]) => {
        const canvas = document.querySelector('#canvas');
        const canvasRect = canvas.getBoundingClientRect();
        const state = JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'));
        return {
            x: canvasRect.left + (widgetX + widgetWidth / 2) * canvasRect.width / state.logicalWidth,
            y: canvasRect.top + (widgetY + widgetHeight / 2) * canvasRect.height / state.logicalHeight,
        };
    }, [x, y, width, height]);
    await page.mouse.click(point.x, point.y);
    await page.waitForTimeout(600);
}

async function capture(page, label, width, height, result, settleMilliseconds = 0) {
    if (!shouldCapture(label)) return;
    await page.setViewportSize({ width, height });
    await waitForDisplay(page);
    if (settleMilliseconds) await page.waitForTimeout(settleMilliseconds);
    const current = await status(page);
    await page.screenshot({ path: resolve(artifactDir, `${label}.png`) });
    result.push({ label, viewport: `${width}x${height}`, logical: `${current.logicalWidth}x${current.logicalHeight}`, state: current.state });
}

async function captureCurrent(page, label, result, settleMilliseconds = 0) {
    if (!shouldCapture(label)) return;
    const viewport = page.viewportSize();
    if (settleMilliseconds) await page.waitForTimeout(settleMilliseconds);
    const current = await status(page);
    await page.screenshot({ path: resolve(artifactDir, `${label}.png`) });
    result.push({ label, viewport: `${viewport.width}x${viewport.height}`, logical: `${current.logicalWidth}x${current.logicalHeight}`, state: current.state });
}

async function captureVariants(page, prefix, names, result, settleMilliseconds = 0) {
    for (const name of names) {
        const [width, height] = variants[name];
        await capture(page, `${prefix}-${name === 'standard' ? '4x3' : name === 'ultrawide' ? '21x9' : name === 'widescreen' ? '16x9' : name}`,
            width, height, result, settleMilliseconds);
    }
}

async function gameKey(page, keyCode, pressed) {
    await page.evaluate(([key, isPressed]) => {
        Module.ccall('WasmUiTestKey', null, ['number', 'number'], [key, isPressed ? 1 : 0]);
    }, [keyCode, pressed]);
}

async function gameMouseButton(page, pressed) {
    await page.evaluate((isPressed) => {
        Module.ccall('WasmUiTestMouseButton', null, ['number'], [isPressed ? 1 : 0]);
    }, pressed);
}

async function requestSuicide(page) {
    await page.evaluate(() => Module.ccall('WasmUiTestRequestSuicide', null, [], []));
}

async function toggleHelp(page) {
    await page.evaluate(() => Module.ccall('WasmUiTestToggleHelp', null, [], []));
}

async function selectLobbyClanTab(page) {
    await page.evaluate(() => Module.ccall('WasmUiTestSelectLobbyClanTab', null, [], []));
    await page.waitForTimeout(600);
}

async function selectLobbyFriendTab(page) {
    await page.evaluate(() => Module.ccall('WasmUiTestSelectLobbyFriendTab', null, [], []));
    await page.waitForTimeout(600);
}

async function selectLobbyChannelTab(page) {
    await page.evaluate(() => Module.ccall('WasmUiTestSelectLobbyChannelTab', null, [], []));
    await page.waitForTimeout(600);
}

async function getWidgetRect(page, name) {
    const rect = await page.evaluate((widgetName) => Module.ccall('WasmGetWidgetRect', 'string', ['string'], [widgetName]), name);
    if (!rect) throw new Error(`Widget not available: ${name}`);
    const [x, y, width, height] = rect.split(',').map(Number);
    return { x, y, width, height };
}

function assertScaledSize(label, smaller, larger, ratio) {
    for (const key of ['width', 'height']) {
        const expected = Math.round(smaller[key] * ratio);
        if (Math.abs(larger[key] - expected) > 1)
            throw new Error(`${label} ${key} did not scale uniformly (${larger[key]} != ${expected})`);
    }
}

async function assertFullscreenWidget(page, name) {
    const rect = await getWidgetRect(page, name);
    const current = await status(page);
    if (rect.x !== 0 || rect.y !== 0 || rect.width !== current.logicalWidth || rect.height !== current.logicalHeight)
        throw new Error(`${name} is not a full-screen container: ${JSON.stringify(rect)} at ${current.logicalWidth}x${current.logicalHeight}`);
}

if (!userId || !password) throw new Error('Set GUNZ_TEST_ID and GUNZ_TEST_PASSWORD.');
if (!['full', 'lobby', 'quest'].includes(scenario)) throw new Error('GUNZ_UI_SCENARIO must be full, lobby, or quest.');
if (!['full', 'fast'].includes(profile)) throw new Error('GUNZ_UI_PROFILE must be full or fast.');
if (!['solo', 'tdm', 'quest'].includes(gameMode)) throw new Error('GUNZ_UI_GAME_MODE must be solo, tdm, or quest.');
if (gameMode === 'tdm' && (!tdmUserId || !tdmPassword)) throw new Error('Set GUNZ_TDM_TEST_ID and GUNZ_TDM_TEST_PASSWORD for TDM.');
if (!existsSync(resolve(buildDir, 'GunzWasm.html'))) throw new Error(`Client build not found: ${buildDir}`);
if (!existsSync(browserPath)) throw new Error(`Chromium not found: ${browserPath}`);

const result = [];
await mkdir(artifactDir, { recursive: true });
await mkdir(assetCacheDir, { recursive: true });
const { server, url } = await serveBuild(buildDir);
let browser;
let opponentContext;
try {
    browser = await chromium.launch({ headless: true, executablePath: browserPath, args: [
        '--use-angle=swiftshader', '--enable-unsafe-swiftshader',
        '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding',
    ] });
    const page = await (await browser.newContext({ viewport: { width: 1280, height: 720 } })).newPage();
    page.on('pageerror', (error) => console.log(`[primary:error] ${error.message}`));
    if (process.env.GUNZ_UI_DEBUG) {
        page.on('console', (message) => console.log(`[browser:${message.type()}] ${message.text()}`));
        page.on('pageerror', (error) => console.log(`[browser:error] ${error.message}`));
        page.on('websocket', (socket) => {
            console.log(`[websocket] ${socket.url()}`);
            socket.on('framesent', (event) => console.log(`[websocket:sent] ${event.payload.length} bytes`));
            socket.on('framereceived', (event) => console.log(`[websocket:received] ${event.payload.length} bytes`));
            socket.on('socketerror', (error) => console.log(`[websocket:error] ${error}`));
            socket.on('close', () => console.log('[websocket] closed'));
        });
    }
    await page.route(`${assetPrefix}**`, async (route) => {
        const body = await getAsset(route.request().url());
        await route.fulfill({
            status: 200,
            body,
            headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' },
        });
    });
    console.log('Opening client');
    await page.goto(`${url}?server_mode=websocket&ws_server=ws://127.0.0.1:6032`, { waitUntil: 'domcontentloaded', timeout: 60_000 });
    console.log('Launching client');
    await page.locator('#launch-btn').click();
    await waitForDisplay(page);
    await capture(page, 'login-server-list-21x9', 2560, 1080, result, 1_000);
    console.log('Opening greeter');
    await invokeTestHook(page, 'WasmUiTestShowGreeter');
    await waitForState(page, 6);
    await captureVariants(page, 'greeter', ['standard', 'ultrawide', 'portrait', 'widescreen'], result, 1_000);
    await assertFullscreenWidget(page, 'Greeter');
    await invokeTestHook(page, 'WasmUiTestReturnToLogin');
    await waitForState(page, 2);
    console.log('Opening password login');
    await page.locator('#password-login-btn').click();
    const inputs = page.locator('.text-overlay-item');
    await inputs.nth(0).fill(userId);
    await inputs.nth(1).fill(password);
    await clickWidget(page, 'SelectedServer');
    console.log('Submitting login');
    await clickWidget(page, 'LoginOK');
    await waitForState(page, 7, 60_000);
    if (createCharacterName)
        await invokeTestHook(page, 'WasmUiTestCreateCharacter', ['string'], [createCharacterName]);
    await waitForFlag(page, 'characterSelectionReady', true, 60_000);
    await waitForFlag(page, 'selectedCharacterLoaded', true, 180_000);
    await capture(page, 'character-select-4x3', 1024, 768, result, 1_000);
    await capture(page, 'character-select-21x9', 2560, 1080, result, 1_000);
    await capture(page, 'character-select-portrait', 480, 900, result, 1_000);
    await capture(page, 'character-select-16x9', 1920, 1080, result, 1_000);
    if (runLobbyAudit && gameMode !== 'tdm') {
        console.log('Opening character creation');
        await clickWidget(page, 'CS_CreateChar');
        await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === 8, null, { timeout: 30_000 });
        await captureVariants(page, 'character-create', ['standard', 'ultrawide', 'portrait', 'widescreen'], result, 1_000);
        await clickWidget(page, 'CC_Cancel');
        await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === 7, null, { timeout: 30_000 });
        await clickWidget(page, 'CS_DeleteChar');
        await capture(page, 'character-delete-confirm-16x9', 1920, 1080, result, 500);
        await capture(page, 'character-delete-confirm-portrait', 480, 900, result, 500);
        await clickWidget(page, 'CS_CloseConfirmDeleteCharButton');
    }
    console.log('Selecting character');
    await page.evaluate(() => Module.ccall('WasmUiTestSelectCurrentCharacter', null, [], []));
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === 4, null, { timeout: 60_000 });
    console.log('Lobby reached');
    const closeBounty = page.locator('.gunz-daily-bounty-close');
    if (await closeBounty.count()) await closeBounty.click();

    await capture(page, 'lobby-4x3', 1024, 768, result);
    await capture(page, 'lobby-16x10', 1280, 800, result);
    await capture(page, 'lobby-irregular-wide', 1365, 768, result);
    await capture(page, 'lobby-near-4x3', 1000, 777, result);
    await capture(page, 'lobby-16x9', 1920, 1080, result);
    await capture(page, 'lobby-21x9', 2560, 1080, result);
    await capture(page, 'lobby-portrait', 480, 900, result);

    if (runLobbyAudit && gameMode !== 'tdm') {
    await selectLobbyClanTab(page);
    const clanFramePortrait = await getWidgetRect(page, 'LobbyPlayerListClanCreateFrame');
    const clanButtonPortrait = await getWidgetRect(page, 'LobbyPlayerListTabClanCreateButton');
    await captureCurrent(page, 'lobby-clan-create-portrait', result);
    await capture(page, 'lobby-clan-create-16x9', 1920, 1080, result);
    const clanFrame16x9 = await getWidgetRect(page, 'LobbyPlayerListClanCreateFrame');
    const clanButton16x9 = await getWidgetRect(page, 'LobbyPlayerListTabClanCreateButton');
    const clanButtonVisible = await page.evaluate(() => Module.ccall('WasmUiTestIsWidgetVisible', 'number', ['string'], ['LobbyPlayerListTabClanCreateButton']));
    console.log('Clan panel at 16:9', { frame: clanFrame16x9, button: clanButton16x9, buttonVisible: Boolean(clanButtonVisible) });
    assertScaledSize('Clan creation frame', clanFramePortrait, clanFrame16x9, 2.25);
    assertScaledSize('Clan creation button', clanButtonPortrait, clanButton16x9, 2.25);
    await page.evaluate(() => Module.ccall('WasmUiTestOpenClanCreateDialog', null, [], []));
    const clanDialog = await getWidgetRect(page, 'ClanCreateDialog');
    await captureCurrent(page, 'clan-create-dialog-16x9', result);
    const clanDialogVisible = await page.evaluate(() => Module.ccall('WasmUiTestIsWidgetVisible', 'number', ['string'], ['ClanCreateDialog']));
    if (clanDialog.width <= 1 || clanDialog.height <= 1 || !clanDialogVisible)
        throw new Error(`Clan creation dialog did not open (${JSON.stringify(clanDialog)}).`);
    await clickWidget(page, 'ClanCreateDialogClose');
    const clanDialogClosed = await page.evaluate(() => Module.ccall('WasmUiTestIsWidgetVisible', 'number', ['string'], ['ClanCreateDialog']));
    if (clanDialogClosed)
        throw new Error('Clan creation dialog did not close.');
    await capture(page, 'lobby-clan-create-21x9', 2560, 1080, result);
    const clanFrame21x9 = await getWidgetRect(page, 'LobbyPlayerListClanCreateFrame');
    const clanButton21x9 = await getWidgetRect(page, 'LobbyPlayerListTabClanCreateButton');
    assertScaledSize('Clan creation frame', clanFrame16x9, clanFrame21x9, 1.0);
    assertScaledSize('Clan creation button', clanButton16x9, clanButton21x9, 1.0);
    await selectLobbyFriendTab(page);
    await capture(page, 'lobby-friends-16x9', 1920, 1080, result);
    await capture(page, 'lobby-friends-portrait', 480, 900, result);
    await selectLobbyChannelTab(page);
    await capture(page, 'lobby-after-clan-tab-16x9', 1920, 1080, result);
    }

    // TDM skips only lobby-specific assertions; it must still reach the shared
    // stage and combat path below.
    if (runLobbyAudit) {
    await capture(page, 'lobby-before-portrait-pointer', 480, 900, result);

    // Exercise actual browser pointer coordinates while the canvas is centered
    // inside a portrait viewport. These controls cover a top navigation target
    // and a lower-corner close target.
    await clickWidget(page, 'ShopCaller');
    await captureCurrent(page, 'shop-portrait-pointer-open', result);
    await clickWidget(page, 'ShopClose');
    await captureCurrent(page, 'lobby-portrait-pointer-close', result);

    await capture(page, 'lobby-before-shop', 1920, 1080, result);
    await clickWidget(page, 'ShopCaller');
    await capture(page, 'shop-irregular-wide', 1365, 768, result);
    await capture(page, 'shop-16x9', 1920, 1080, result);
    await capture(page, 'shop-21x9', 2560, 1080, result);
    await capture(page, 'shop-portrait', 480, 900, result);
    await capture(page, 'shop-16x9', 1920, 1080, result);
    if (exerciseTransactions) {
        await clickWidget(page, 'AllEquipmentList');
        await captureCurrent(page, 'shop-item-selected-16x9', result, 300);
        await clickWidget(page, 'BuyConfirmCaller');
        await captureCurrent(page, 'shop-after-buy-16x9', result, 1_000);
    }
    await clickWidget(page, 'ShopClose');

    await clickWidget(page, 'EquipmentCaller');
    await capture(page, 'equipment-irregular-wide', 1365, 768, result);
    await capture(page, 'equipment-16x9', 1920, 1080, result);
    await capture(page, 'equipment-21x9', 2560, 1080, result);
    await capture(page, 'equipment-portrait', 480, 900, result);
    await capture(page, 'equipment-16x9', 1920, 1080, result);
    if (exerciseTransactions) {
        await clickWidget(page, 'MyAllEquipmentList');
        await captureCurrent(page, 'equipment-item-selected-16x9', result, 300);
        await clickWidget(page, 'SellConfirmCaller');
        await captureCurrent(page, 'equipment-after-sell-16x9', result, 1_000);
    }
    await clickWidget(page, 'EquipmentClose');

    await clickWidget(page, 'LobbyOptionFrame');
    await capture(page, 'options-irregular-wide', 1365, 768, result);
    await capture(page, 'options-16x9', 1920, 1080, result);
    await capture(page, 'options-21x9', 2560, 1080, result);
    await capture(page, 'options-portrait', 480, 900, result);
    await capture(page, 'options-16x9', 1920, 1080, result);
    await clickWidget(page, 'ScreenResolution');
    await captureCurrent(page, 'options-resolution-list-16x9', result);
    await clickWidget(page, 'ScreenResolution');
    await page.evaluate(() => Module.ccall('WasmUiTestShowResizeConfirm', null, ['number'], [0]));
    await captureCurrent(page, 'options-resize-confirm-16x9', result, 300);
    await clickWidget(page, 'ResizeCancel');
    await page.evaluate(() => Module.ccall('WasmUiTestShowResizeConfirm', null, ['number'], [1]));
    await capture(page, 'options-view-confirm-portrait', 480, 900, result, 300);
    await clickWidget(page, 'ResizeReject');
    await page.evaluate(() => Module.ccall('WasmUiTestShowNetworkPortConfirm', null, [], []));
    await capture(page, 'options-network-port-confirm-16x9', 1920, 1080, result, 300);
    await clickWidget(page, 'NetworkPortChangeCancel');
    await clickWidget(page, 'CancelOptionButton');

    if (gameMode !== 'tdm') {
        await invokeTestHook(page, 'WasmUiTestShowGenericConfirm');
        await capture(page, 'generic-confirm-portrait', 480, 900, result, 300);
        await invokeTestHook(page, 'WasmUiTestDismissGenericConfirm');
        await page.waitForTimeout(300);
    }

    if (scenario === 'lobby') {
        console.log('Lobby scenario complete');
    } else {
    await capture(page, 'lobby-before-stage-create', 1920, 1080, result);
    await clickWidget(page, 'StageCreateFrameCaller');
    await capture(page, 'stage-create-irregular-wide', 1365, 768, result);
    await capture(page, 'stage-create-16x9', 1920, 1080, result);
    await capture(page, 'stage-create-21x9', 2560, 1080, result);
    await capture(page, 'stage-create-portrait', 480, 900, result);
    console.log('Creating stage');
    // Submit the modal from portrait mode, validating scaled modal hit testing
    // and a server-side state transition rather than only visual placement.
    let stageCreated = false;
    if (gameMode === 'tdm') {
        await invokeTestHook(page, 'WasmUiTestCreateStage');
        try {
            await waitForState(page, 5, 30_000);
            stageCreated = true;
        } catch {
            stageCreated = false;
        }
    } else {
        for (let attempt = 0; attempt < 2 && !stageCreated; attempt += 1) {
            await clickWidget(page, 'StageCreateBtn');
            try {
                await waitForState(page, 5, 30_000);
                stageCreated = true;
            } catch {
                if (attempt === 0) await page.waitForTimeout(1_000);
            }
        }
    }
    if (!stageCreated) throw new Error('MatchServer did not acknowledge stage creation after two requests.');
    await captureCurrent(page, 'stage-portrait-pointer-created', result);
    if (gameMode === 'tdm') {
        await invokeTestHook(page, 'WasmUiTestSetTdmStage');
        await waitForFlag(page, 'stageGameType', 9);
        const stage = await status(page);
        if (!stage.stageUidHigh && !stage.stageUidLow) throw new Error('Created TDM stage has no UID.');
        console.log('Joining TDM stage', { high: stage.stageUidHigh, low: stage.stageUidLow });
        opponentContext = await browser.newContext({ viewport: { width: 1280, height: 720 } });
        const opponent = await opponentContext.newPage();
        if (process.env.GUNZ_UI_DEBUG) {
            opponent.on('console', (message) => console.log(`[opponent:${message.type()}] ${message.text()}`));
            opponent.on('pageerror', (error) => console.log(`[opponent:error] ${error.message}`));
            opponent.on('crash', () => console.log('[opponent] page crashed'));
        }
        await opponent.route(`${assetPrefix}**`, async (route) => {
            const body = await getAsset(route.request().url());
            await route.fulfill({ status: 200, body, headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' } });
        });
        await opponent.goto(`${url}?server_mode=websocket&ws_server=ws://127.0.0.1:6032`, { waitUntil: 'domcontentloaded', timeout: 60_000 });
        await opponent.locator('#launch-btn').click();
        await waitForDisplay(opponent);
        await opponent.locator('#password-login-btn').click();
        const opponentInputs = opponent.locator('.text-overlay-item');
        await opponentInputs.nth(0).fill(tdmUserId);
        await opponentInputs.nth(1).fill(tdmPassword);
        await clickWidget(opponent, 'SelectedServer');
        await clickWidget(opponent, 'LoginOK');
        await waitForState(opponent, 7, 60_000);
        await waitForFlag(opponent, 'characterSelectionReady', true, 60_000);
        await waitForFlag(opponent, 'selectedCharacterLoaded', true, 180_000);
        await invokeTestHook(opponent, 'WasmUiTestSelectCurrentCharacter');
        await waitForState(opponent, 4, 180_000);
        await invokeTestHook(opponent, 'WasmUiTestJoinStage', ['number', 'number'], [stage.stageUidHigh, stage.stageUidLow]);
        await waitForState(opponent, 5, 60_000);
        await invokeTestHook(page, 'WasmUiTestSetTeam', ['number'], [2]);
        await invokeTestHook(opponent, 'WasmUiTestSetTeam', ['number'], [3]);
        await invokeTestHook(page, 'WasmUiTestSetReady');
        await invokeTestHook(opponent, 'WasmUiTestSetReady');
        await page.waitForTimeout(1_000);
        console.log('TDM opponent joined stage');
    }

    if (gameMode === 'quest') {
        await invokeTestHook(page, 'WasmUiTestSetQuestStage');
        await waitForFlag(page, 'stageGameType', 7, 30_000);
    }
    console.log('Starting game');
    if (gameMode === 'tdm')
        await invokeTestHook(page, 'WasmUiTestStartStage');
    else
        await clickWidget(page, 'GameStart');
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === 1, null, { timeout: 90_000 });
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).gameReady, null, { timeout: 180_000 });
    if (gameMode === 'tdm') await waitForFlag(page, 'matchGameType', 9, 30_000);
    if (gameMode === 'quest') await waitForFlag(page, 'matchGameType', 7, 30_000);
    if (opponentContext) {
        const opponent = opponentContext.pages()[0];
        await waitForState(opponent, 1, 90_000);
        await waitForFlag(opponent, 'gameReady', true, 180_000);
        await waitForFlag(opponent, 'matchGameType', 9, 30_000);
        await waitForFlag(page, 'playerTeam', 2, 30_000);
        await waitForFlag(opponent, 'playerTeam', 3, 30_000);
        const primaryStatus = await status(page);
        await invokeTestHook(opponent, 'WasmUiTestReportKilledBy', ['number', 'number'], [primaryStatus.playerUidHigh, primaryStatus.playerUidLow]);
        await waitForFlag(page, 'redTeamKills', 1, 30_000);
        console.log('TDM red-team HUD update confirmed');
    }
    await page.waitForTimeout(2_000);
    await capture(page, 'gameplay-4x3', 1024, 768, result, 2_000);
    await invokeTestHook(page, 'WasmUiTestShowQuestKo', ['number'], [20]);
    await captureCurrent(page, 'quest-ko-initial-4x3', result, 1_000);
    await captureCurrent(page, 'quest-ko-persistent-4x3', result, 3_000);
    await toggleHelp(page);
    await captureCurrent(page, 'gameplay-help-4x3', result, 1_000);
    await capture(page, 'gameplay-help-21x9', 2560, 1080, result, 2_000);
    await capture(page, 'gameplay-help-portrait', 480, 900, result, 2_000);
    await toggleHelp(page);
    await capture(page, 'gameplay-4x3-after-help', 1024, 768, result, 2_000);
    await gameKey(page, 13, true);
    await gameKey(page, 13, false);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).chatVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-chat-4x3', result);
    await capture(page, 'gameplay-chat-portrait', 480, 900, result, 2_000);
    await capture(page, 'gameplay-4x3-after-chat-portrait', 1024, 768, result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).chatVisible, null, { timeout: 10_000 });
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-menu-4x3', result, 2_000);
    await capture(page, 'gameplay-menu-portrait', 480, 900, result, 2_000);
    await capture(page, 'gameplay-4x3-after-menu-portrait', 1024, 768, result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await gameKey(page, 9, true);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-scoreboard-4x3', result);
    await capture(page, 'gameplay-scoreboard-portrait', 480, 900, result, 2_000);
    await capture(page, 'gameplay-4x3-after-scoreboard-portrait', 1024, 768, result, 2_000);
    await gameKey(page, 9, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    await capture(page, 'gameplay-irregular-wide', 1365, 768, result, 2_000);
    await capture(page, 'gameplay-near-4x3', 1000, 777, result, 2_000);
    await capture(page, 'gameplay-portrait', 480, 900, result, 2_000);
    await capture(page, 'gameplay-16x9', 1920, 1080, result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-menu-16x9', result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await gameKey(page, 9, true);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-scoreboard-16x9', result);
    await gameKey(page, 9, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    await capture(page, 'gameplay-21x9', 2560, 1080, result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-menu-21x9', result, 2_000);
    await gameKey(page, 27, true);
    await gameKey(page, 27, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).menuVisible, null, { timeout: 10_000 });
    await gameKey(page, 9, true);
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    await captureCurrent(page, 'gameplay-scoreboard-21x9', result);
    await gameKey(page, 9, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).scoreboardVisible, null, { timeout: 10_000 });
    // The server only accepts suicide during the active round. A resize-heavy
    // visual audit can reach this point just before that transition, so retry
    // the same normal server request instead of relying on timing.
    let characterDied = false;
    for (let attempt = 0; attempt < 3 && !characterDied; attempt += 1) {
        await requestSuicide(page);
        try {
            await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).myCharacterDead, null, { timeout: 15_000 });
            characterDied = true;
        } catch {
            await page.waitForTimeout(1_000);
        }
    }
    if (!characterDied) throw new Error('The match server did not accept a suicide request during the active round.');
    await page.waitForFunction(() => {
        const current = JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'));
        return current.respawnSeconds > 0 && current.respawnSeconds <= 5;
    }, null, { timeout: 30_000 });
    await captureCurrent(page, 'gameplay-respawn-countdown-21x9', result);
    await page.waitForFunction(() => {
        const current = JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'));
        return current.respawnSeconds === 0 && !current.spawnRequested;
    }, null, { timeout: 30_000 });
    await captureCurrent(page, 'gameplay-respawn-prompt-21x9', result);
    await gameMouseButton(page, true);
    await gameMouseButton(page, false);
    await page.waitForFunction(() => !JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).myCharacterDead, null, { timeout: 30_000 });
    await captureCurrent(page, 'gameplay-respawned-21x9', result);
    console.log('Finishing game');
    await page.evaluate(() => Module.ccall('WasmUiTestFinishGame', null, [], []));
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).gameResultVisible, null, { timeout: 30_000 });
    await capture(page, 'game-result-4x3', 1024, 768, result, 1_000);
    await capture(page, 'game-result-21x9', 2560, 1080, result, 1_000);
    await capture(page, 'game-result-portrait', 480, 900, result, 1_000);
    await capture(page, 'game-result-16x9', 1920, 1080, result, 1_000);
    // Standard match results leave automatically after their countdown; this
    // layout has no visible quit button outside ladder matches.
    await page.waitForFunction(() => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === 5, null, { timeout: 30_000 });
    }
    }
} finally {
    if (opponentContext) await opponentContext.close();
    if (browser) await browser.close();
    await new Promise((done) => server.close(done));
    await writeFile(resolve(artifactDir, 'result.json'), JSON.stringify({ scenario, captures: result }, null, 2));
    console.log(`UI audit ${scenario}: ${result.length} captures (details: ${resolve(artifactDir, 'result.json')})`);
}
