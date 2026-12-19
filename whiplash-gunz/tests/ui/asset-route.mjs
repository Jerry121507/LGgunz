/**
 * asset-route.mjs — shared Playwright asset intercept with local cache.
 *
 * Intercepts requests to the game-data CDN and serves from a local cache
 * directory, downloading on first access.  Eliminates CDN round-trips across
 * repeated runs and ensures model assets (man-parts.mrs, woman-parts.mrs, …)
 * are served correctly with CORS headers.
 *
 * Prefix handled:
 *   https://gunz.sigr.io/game-data/   (game data)
 */

import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { dirname, resolve, sep } from 'node:path';

const here = new URL('.', import.meta.url).pathname;

export const CACHE_DIR = resolve(
    process.env.GUNZ_ASSET_CACHE_DIR || `${here}/.asset-cache`
);

const BG_PREFIX  = 'https://gunz.sigr.io/game-data/';

function safePath(root, relPath) {
    const file = resolve(root, `.${decodeURIComponent(relPath)}`);
    if (file !== root && !file.startsWith(`${root}${sep}`))
        throw new Error('Invalid asset path');
    return file;
}

async function cachedFetch(cacheRoot, relPath, originUrl) {
    const file = safePath(cacheRoot, relPath);
    if (existsSync(file)) return readFile(file);
    const response = await fetch(originUrl);
    if (!response.ok) throw new Error(`Asset fetch failed (${response.status}): ${originUrl}`);
    const body = Buffer.from(await response.arrayBuffer());
    await mkdir(dirname(file), { recursive: true });
    const tmp = `${file}.tmp`;
    await writeFile(tmp, body);
    await rename(tmp, file);
    return body;
}

const ASSET_HEADERS = {
    'access-control-allow-origin': '*',
    'content-type': 'application/octet-stream',
};

/**
 * Register Playwright route handlers for both CDN prefixes on `page`.
 * Assets are cached in CACHE_DIR and fetched from origin on first access.
 *
 * Some assets (e.g. Model/man_ogz.mrs, woman_ogz.mrs) are loaded via
 * AssetLoader::FetchCacheOnly, which only checks the browser Cache API and
 * never makes an HTTP request.  Playwright route() cannot intercept these.
 * The addInitScript below overrides cache.match() so a cache miss falls back
 * to a plain HTTP fetch — which IS intercepted by our route handlers — and
 * then populates the cache for subsequent FetchCacheOnly probes.
 *
 * Pass `{ probeFallback: false }` to keep those probes real, like a first
 * visit with an empty browser cache.
 */
export async function setupAssetRoutes(page, { probeFallback = true } = {}) {
    // Must be registered before page.goto() so it runs in every page context.
    if (probeFallback) await page.addInitScript(() => {
        if (typeof caches === 'undefined') return;
        const _open = caches.open.bind(caches);
        caches.open = async function (name) {
            const cache = await _open(name);
            const _match = cache.match.bind(cache);
            cache.match = async function (request, options) {
                const result = await _match(request, options);
                if (result && result.ok) return result;
                // Cache miss: fall back to HTTP so the Playwright route handler
                // (registered outside this init script) can serve the file.
                try {
                    const url = typeof request === 'string' ? request
                        : (request instanceof Request ? request.url : String(request));
                    const resp = await fetch(url);
                    if (resp && resp.ok) {
                        // Populate cache so the next FetchCacheOnly probe finds it.
                        await cache.put(url, resp.clone());
                        return resp;
                    }
                } catch (_) { /* leave as miss — caller handles failure */ }
                return result;
            };
            return cache;
        };
    });

    await page.route(`${BG_PREFIX}**`, async route => {
        const url = route.request().url();
        const relPath = new URL(url).pathname.slice('/game-data'.length);
        try {
            const body = await cachedFetch(CACHE_DIR, relPath, url);
            await route.fulfill({ status: 200, body, headers: ASSET_HEADERS });
        } catch (e) {
            console.error(`[asset-route] bg fetch error: ${e.message}`);
            await route.continue();
        }
    });
}
