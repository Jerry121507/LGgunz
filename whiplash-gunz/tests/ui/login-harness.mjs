// Shared login step for UI scenarios whose subject is not the login screen.
// Scenarios that verify the login UI itself should keep driving the real inputs.

// Logs in through the WasmUiTestLoginWithPassword hook, which fills the login
// form and runs the production LoginOK listener without overlay inputs or
// canvas clicks. Call it once the client runtime is ready (status.ready).
//
// Unlike the UI path, the hook logs in immediately, so the character-select 3D
// preview can request model files before the background archives (for example
// Model/woman-parts.mrs) are mounted. By default this waits for
// status.backgroundAssetsReady first; pass waitForBackgroundAssets: false only
// for scenarios that never reach character select.
//
// Resolves when the login request has been issued, not when it succeeds, so
// callers still wait for their expected post-login state. Needs a
// GUNZ_UI_TEST_HARNESS=ON client build and a WebSocket endpoint in the page URL
// (?server_mode=websocket&ws_server=...).
export async function loginWithPassword(page, userId, password, {
    timeout = 30_000,
    waitForBackgroundAssets = true,
    backgroundAssetsTimeout = 180_000,
} = {}) {
    if (!userId || !password) throw new Error('loginWithPassword needs a user id and a password.');
    if (waitForBackgroundAssets) {
        await page.waitForFunction(
            () => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).backgroundAssetsReady === true,
            null,
            { timeout: backgroundAssetsTimeout, polling: 250 },
        );
    }
    await page.waitForFunction(
        ([id, secret]) => Module.ccall('WasmUiTestLoginWithPassword', 'number',
            ['string', 'string'], [id, secret]) === 1,
        [userId, password],
        { timeout, polling: 250 },
    );
}
