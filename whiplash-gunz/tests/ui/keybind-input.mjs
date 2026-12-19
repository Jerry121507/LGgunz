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

const mimeTypes = {
    '.css': 'text/css', '.html': 'text/html', '.js': 'text/javascript',
    '.wasm': 'application/wasm',
};

function safeFile(root, requestPath) {
    const file = resolve(root, `.${decodeURIComponent(requestPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid request path');
    return file;
}

async function startStaticServer(root) {
    const server = createServer(async (request, response) => {
        try {
            const path = new URL(request.url, 'http://127.0.0.1').pathname;
            const file = safeFile(root, path === '/' ? '/GunzWasm.html' : path);
            response.writeHead(200, { 'content-type': mimeTypes[extname(file)] || 'application/octet-stream' });
            response.end(await readFile(file));
        } catch {
            response.writeHead(404);
            response.end('Not found');
        }
    });
    await new Promise((done) => server.listen(0, '127.0.0.1', done));
    return { server, url: `http://127.0.0.1:${server.address().port}/GunzWasm.html` };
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

async function waitForReady(page) {
    await page.waitForFunction(() => {
        try {
            return Boolean(window.Module?.calledRun)
                && JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).ready;
        } catch {
            return false;
        }
    }, null, { timeout: 120_000 });
}

async function actionKeys(page, widget) {
    return page.evaluate((name) => [
        Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 0]),
        Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 1]),
    ], widget);
}

async function focusAndPrime(page, widget) {
    const focused = await page.evaluate((name) => Module.ccall(
        'WasmUiTestFocusActionKey', 'number', ['string'], [name]), widget);
    if (!focused) throw new Error(`Could not focus ActionKey widget: ${widget}`);

    // The legacy exclusive listener ignores its first DirectInput event after
    // focus. Shift supplies that harmless browser key event without changing
    // the binding asserted below.
    await page.keyboard.press('Shift');
    await page.waitForTimeout(50);
}

async function bindWithBrowserKey(page, widget, key, expected) {
    await focusAndPrime(page, widget);
    await page.keyboard.press(key);
    await page.waitForFunction(([name, value]) => {
        const primary = Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 0]);
        const alternate = Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 1]);
        return primary === value || alternate === value;
    }, [widget, expected], { timeout: 5_000 });
}

async function bindWithCode(page, widget, code, expected) {
    await focusAndPrime(page, widget);
    await page.evaluate((keyboardCode) => {
        for (const type of ['keydown', 'keyup']) {
            document.dispatchEvent(new KeyboardEvent(type, {
                bubbles: true,
                cancelable: true,
                code: keyboardCode,
            }));
        }
    }, code);
    await page.waitForFunction(([name, value]) => {
        const primary = Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 0]);
        const alternate = Module.ccall('WasmUiTestGetActionKey', 'number', ['string', 'number'], [name, 1]);
        return primary === value || alternate === value;
    }, [widget, expected], { timeout: 5_000 });
}

async function main() {
    if (!existsSync(resolve(buildDir, 'GunzWasm.html')))
        throw new Error(`No client build at ${buildDir}. Build with GUNZ_UI_TEST_HARNESS=ON first.`);
    if (!existsSync(browserPath)) throw new Error(`Chromium not found: ${browserPath}`);

    await mkdir(artifactDir, { recursive: true });
    await mkdir(assetCacheDir, { recursive: true });
    const result = { cases: [], consoleErrors: [] };
    const { server, url } = await startStaticServer(buildDir);
    let browser;
    try {
        browser = await chromium.launch({
            headless: true,
            executablePath: browserPath,
            args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'],
        });
        const page = await browser.newPage({ viewport: { width: 1280, height: 720 } });
        page.on('console', (message) => {
            if (message.type() === 'error') result.consoleErrors.push(message.text());
        });
        page.on('pageerror', (error) => result.consoleErrors.push(error.message));
        await page.route(`${assetPrefix}**`, async (route) => {
            await route.fulfill({
                status: 200,
                body: await getAsset(route.request().url()),
                headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' },
            });
        });

        await page.goto(`${url}?server_mode=websocket&ws_server=ws://127.0.0.1:6032`, {
            waitUntil: 'domcontentloaded', timeout: 60_000,
        });
        await page.locator('#launch-btn').click();
        await waitForReady(page);

        const cases = [
            ['ReloadActionKey', 'Tab', 0x0F],
            ['BowActionKey', 'Escape', 0x01],
            ['WaveActionKey', 'F9', 0x43],
            ['LaughActionKey', 'ScrollLock', 0x46],
        ];
        for (const [widget, key, expected] of cases) {
            await bindWithBrowserKey(page, widget, key, expected);
            result.cases.push({ widget, key, expected, values: await actionKeys(page, widget) });
        }

        // Playwright cannot produce every physical international keyboard key.
        // Synthetic events still exercise the browser callback's `code` mapping.
        const codeCases = [
            ['CryActionKey', 'PrintScreen', 0xB7],
            ['DanceActionKey', 'IntlYen', 0x7D],
            ['MeleeWeaponActionKey', 'NonConvert', 0x7B],
        ];
        for (const [widget, code, expected] of codeCases) {
            await bindWithCode(page, widget, code, expected);
            result.cases.push({ widget, code, expected, values: await actionKeys(page, widget) });
        }

        if (result.consoleErrors.length)
            throw new Error(`Browser console errors: ${result.consoleErrors.join('; ')}`);
        console.log(`keybind-input: ${result.cases.length} cases passed`);
    } finally {
        if (browser) await browser.close();
        await new Promise((done) => server.close(done));
        await writeFile(resolve(artifactDir, 'keybind-input.json'), `${JSON.stringify(result, null, 2)}\n`);
    }
}

await main();
