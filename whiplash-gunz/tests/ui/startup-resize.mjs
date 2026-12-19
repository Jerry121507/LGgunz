import { createHash } from 'node:crypto';
import { createServer } from 'node:http';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, extname, relative, resolve, sep } from 'node:path';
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
    '.json': 'application/json', '.wasm': 'application/wasm',
};

function safeFile(root, requestPath) {
    const file = resolve(root, `.${decodeURIComponent(requestPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`)) throw new Error('Invalid request path');
    return file;
}

async function startStaticServer(root) {
    const server = createServer(async (request, response) => {
        try {
            const requestUrl = new URL(request.url, 'http://127.0.0.1');
            const file = safeFile(root, requestUrl.pathname === '/' ? '/GunzWasm.html' : requestUrl.pathname);
            const body = await readFile(file);
            response.writeHead(200, { 'content-type': mimeTypes[extname(file)] || 'application/octet-stream' });
            response.end(body);
        } catch {
            response.writeHead(404);
            response.end('Not found');
        }
    });
    await new Promise((resolveServer) => server.listen(0, '127.0.0.1', resolveServer));
    const address = server.address();
    return { server, url: `http://127.0.0.1:${address.port}/GunzWasm.html` };
}

function assetCachePath(url) {
    const path = new URL(url).pathname;
    if (!path.startsWith('/game-data/')) throw new Error(`Unexpected asset URL: ${url}`);
    return safeFile(assetCacheDir, path.slice('/game-data'.length));
}

async function getAsset(url, assets) {
    const cachePath = assetCachePath(url);
    let body;
    if (existsSync(cachePath)) {
        body = await readFile(cachePath);
    } else {
        const remote = await fetch(url);
        if (!remote.ok) throw new Error(`Asset fetch failed (${remote.status}): ${url}`);
        body = Buffer.from(await remote.arrayBuffer());
        await mkdir(dirname(cachePath), { recursive: true });
        const temporary = `${cachePath}.tmp`;
        await writeFile(temporary, body);
        await rename(temporary, cachePath);
    }
    assets[relative(assetCacheDir, cachePath)] = {
        bytes: body.byteLength,
        sha256: createHash('sha256').update(body).digest('hex'),
    };
    return body;
}

async function getStatus(page) {
    return page.evaluate(() => {
        const module = window.Module;
        if (!module || typeof module.ccall !== 'function') return null;
        return JSON.parse(module.ccall('WasmGetUiTestStatus', 'string'));
    });
}

async function waitForDisplay(page, width, height) {
    await page.waitForFunction(({ width, height }) => {
        const module = window.Module;
        if (!module || typeof module.ccall !== 'function') return false;
        const status = JSON.parse(module.ccall('WasmGetUiTestStatus', 'string'));
        const target = window.gunzGetTargetResolution();
        const canvas = document.querySelector('#canvas');
        const rect = canvas?.getBoundingClientRect();
        return status.ready
            && status.logicalWidth === target[0]
            && status.logicalHeight === target[1]
            && Math.round(rect?.width || 0) === width
            && Math.round(rect?.height || 0) === height;
    }, { width, height }, { timeout: 120_000 });
}

async function captureCase(page, label, width, height, output) {
    await page.setViewportSize({ width, height });
    await waitForDisplay(page, width, height);
    const status = await getStatus(page);
    const display = await page.evaluate(() => {
        const canvas = document.querySelector('#canvas');
        const rect = canvas.getBoundingClientRect();
        return { cssWidth: rect.width, cssHeight: rect.height, bufferWidth: canvas.width, bufferHeight: canvas.height };
    });
    await page.screenshot({ path: resolve(artifactDir, `${label}.png`) });
    output.cases.push({ label, viewport: { width, height }, display, status });
}

async function main() {
    if (!existsSync(resolve(buildDir, 'GunzWasm.html'))) {
        throw new Error(`No client build at ${buildDir}. Build with GUNZ_UI_TEST_HARNESS=ON first.`);
    }
    if (!existsSync(browserPath)) throw new Error(`Chromium not found: ${browserPath}`);
    await mkdir(artifactDir, { recursive: true });
    await mkdir(assetCacheDir, { recursive: true });

    const assets = {};
    const output = { cases: [], assets, consoleErrors: [] };
    const { server, url } = await startStaticServer(buildDir);
    let browser;
    try {
        browser = await chromium.launch({
            headless: true,
            executablePath: browserPath,
            args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'],
        });
        const context = await browser.newContext({ viewport: { width: 1280, height: 720 }, deviceScaleFactor: 1 });
        const page = await context.newPage();
        await page.route(`${assetPrefix}**`, async (route) => {
            const body = await getAsset(route.request().url(), assets);
            await route.fulfill({
                status: 200,
                body,
                headers: { 'access-control-allow-origin': '*', 'content-type': 'application/octet-stream' },
            });
        });
        page.on('console', (message) => {
            if (message.type() === 'error') output.consoleErrors.push(message.text());
        });
        page.on('pageerror', (error) => output.consoleErrors.push(error.message));

        await page.goto(`${url}?server_mode=websocket&ws_server=ws://127.0.0.1:6032`, { waitUntil: 'domcontentloaded' });
        await page.locator('#launch-btn').click();
        await captureCase(page, 'startup-1280x720', 1280, 720, output);
        await captureCase(page, 'startup-1920x1080', 1920, 1080, output);
        await captureCase(page, 'startup-1024x768', 1024, 768, output);
    } finally {
        if (browser) await browser.close();
        await new Promise((resolveServer) => server.close(resolveServer));
        await writeFile(resolve(artifactDir, 'run.json'), `${JSON.stringify(output, null, 2)}\n`);
    }
}

await main();
