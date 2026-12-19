// Stage game-type switches through the stage lobby's game-type combo, as a
// player makes them, and the player's state in the game that follows.
//
// Regression test for the quest -> training spawn-death loop: the Stage Setting
// widgets for HP/AP are missing from the interface, so a combo change used to
// post HP 0 / AP 0, and the server's quest -> non-quest switch turned forced
// HP/AP on: every character spawned with max HP 0 and died at once, in a loop.
//
// One room, one tab, in this order (each game is left back to the stage):
//   dm             the new room as created (Deathmatch): start, play
//   training       combo -> Training: start, play (a plain training room)
//   quest          combo -> Quest: start (the quest starts), leave
//   quest-again    Quest -> Quest: start again, leave
//   quest-training combo -> Training (the switch the bug needed): start, play
//   quest -> gladiator solo: start, play; quest -> gladiator team;
//   gladiator -> quest -> training: start, play; quest -> deathmatch solo / team
// Every played game checks: the player is alive with HP > 0 and max HP > 0 and
// does not die in ST_PLAY_S seconds.  Every switch checks: no forced HP/AP of 0;
// a room that left quest does not keep the quest's P2P lead netcode, except a
// gladiator (swords-only) room, which must have P2P lead and be swords-only.
//
// Driven through exported functions only; the frames are null-drawn
// (WasmUiTestSetNullDraw) from right after load, before login.
// Needs a harness build (GUNZ_UI_TEST_HARNESS=ON) and your own MatchServer.
//
// Env: GUNZ_WS_SERVER (required), GUNZ_BUILD_DIR, GUNZ_TEST_ID/GUNZ_TEST_PASSWORD,
//      GUNZ_ASSET_CACHE_DIR, PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH, ST_PLAY_S (default 15).
// Exit code: 0 pass, 1 a check failed, 2 environment failure (timeout, OOM kill).

import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { readFileSync } from 'node:fs';
import { extname, resolve, sep } from 'node:path';
import { chromium } from 'playwright';
import { loginWithPassword } from './login-harness.mjs';
import { setupAssetRoutes } from './asset-route.mjs';

const here = new URL('.', import.meta.url).pathname;
const buildDir = resolve(process.env.GUNZ_BUILD_DIR || resolve(here, '../../build-harness'));
const WS_SERVER = process.env.GUNZ_WS_SERVER;
const PLAY_S = Number(process.env.ST_PLAY_S || 15);
const userId = process.env.GUNZ_TEST_ID, password = process.env.GUNZ_TEST_PASSWORD;
const GAMETYPE = { dmSolo: 0, dmTeam: 1, gladSolo: 2, gladTeam: 3, training: 5, quest: 7 };   // MMATCH_GAMETYPE
const SWORDS_ONLY = [GAMETYPE.gladSolo, GAMETYPE.gladTeam];
const STATE = { game: 1, lobby: 4, stage: 5, charSelect: 7 };

const log = (...a) => console.log(`[st ${new Date().toISOString().slice(11, 19)}]`, ...a);
const failures = [];
const rows = [];
const check = (name, ok, detail = '') => {
    rows.push({ name, ok: !!ok });
    log(`${ok ? 'PASS' : 'FAIL'} ${name}${detail ? ` -- ${detail}` : ''}`);
    if (!ok) failures.push(name);
};
class EnvFailure extends Error {}

const oomKills = () => {
    try { return Number(/oom_kill (\d+)/.exec(readFileSync('/sys/fs/cgroup/memory.events', 'utf8'))?.[1] ?? 0); }
    catch { return 0; }
};

async function serveBuild(root) {
    const server = createServer(async (req, res) => {
        try {
            const path = new URL(req.url, 'http://127.0.0.1').pathname;
            const file = resolve(root, `.${decodeURIComponent(path === '/' ? '/GunzWasm.html' : path)}`);
            if (!file.startsWith(`${root}${sep}`)) throw new Error('bad path');
            const body = await readFile(file);
            const type = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.css': 'text/css' }[extname(file)]
                || 'application/octet-stream';
            res.writeHead(200, { 'content-type': type }); res.end(body);
        } catch { res.writeHead(404); res.end('not found'); }
    });
    await new Promise(done => server.listen(0, '127.0.0.1', done));
    return { server, url: `http://127.0.0.1:${server.address().port}/GunzWasm.html` };
}

const cc = (page, name, ret = null, types = [], args = []) =>
    page.evaluate(([n, r, t, a]) => Module.ccall(n, r, t, a), [name, ret, types, args]);
const json = async (page, name) => JSON.parse(await cc(page, name, 'string'));
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function waitFor(page, what, fn, arg, timeout) {
    try { return await page.waitForFunction(fn, arg, { timeout, polling: 100 }); }
    catch (e) { throw new EnvFailure(`${what}: ${e.message.split('\n')[0]}`); }
}
const waitState = (page, s, t = 60_000) => waitFor(page, `state ${s}`,
    x => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).state === x, s, t);
const waitFlag = (page, n, v, t) => waitFor(page, `${n}=${v}`,
    ([n, v]) => JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string'))[n] === v, [n, v], t);

async function openClient(browser, url) {
    const page = await (await browser.newContext({ viewport: { width: 1024, height: 768 } })).newPage();
    page.stErrors = [];
    page.on('pageerror', e => { page.stErrors.push(e.message); log('[pageerror]', e.message); });
    page.on('crash', () => { page.stErrors.push('page crashed'); log('page crashed'); });
    page.on('console', m => {
        const t = m.text();
        if (/abort\(|Assertion|RuntimeError|unreachable|memory access out of bounds/i.test(t)) {
            page.stErrors.push(t.slice(0, 200)); log('[console]', t.slice(0, 200));
        }
    });
    await setupAssetRoutes(page);
    await page.goto(`${url}?server_mode=websocket&ws_server=${WS_SERVER}`, { waitUntil: 'domcontentloaded', timeout: 60_000 });
    await page.locator('#launch-btn').click();
    await waitFor(page, 'runtime ready', () => { try { return window.Module && Module.calledRun &&
        JSON.parse(Module.ccall('WasmGetUiTestStatus', 'string')).ready; } catch { return false; } }, null, 120_000);
    // Null-draw before anything else: the frames run, the GPU draws are skipped.
    await cc(page, 'WasmUiTestSetNullDraw', null, ['number'], [1]);
    await waitFlag(page, 'backgroundAssetsReady', true, 180_000);
    return page;
}

// Pick a game type through the combo and wait for the server's echo.  False
// (and a log line) when the channel's combo has no such game type.
async function comboType(page, label, gameType) {
    const ok = await cc(page, 'WasmUiTestStageTypeViaCombo', 'number', ['number'], [gameType]);
    if (!ok) { log(`${label}: the combo has no entry for game type ${gameType}; skipped`); return false; }
    await waitFor(page, `game type ${gameType}`,
        g => JSON.parse(Module.ccall('WasmUiTestStageSettingJson', 'string')).gameType === g, gameType, 15_000);
    await sleep(800);
    const st = await json(page, 'WasmUiTestStageSettingJson');
    log(`${label}: setting ${JSON.stringify(st)}`);
    check(`${label}: no forced HP/AP of 0`, !st.forceHPAP || (st.hp > 0 && st.ap >= 0), JSON.stringify({ forceHPAP: st.forceHPAP, hp: st.hp, ap: st.ap }));
    // Quest forces P2P lead (netcode 2); a room that leaves quest must not keep
    // it, except a swords-only (gladiator) room, which needs it.
    if (SWORDS_ONLY.includes(gameType))
        check(`${label}: P2P lead netcode and swords-only`, st.netcode === 2 && st.swordsOnly === 1,
            `netcode ${st.netcode}, swordsOnly ${st.swordsOnly}`);
    else if (gameType !== GAMETYPE.quest)
        check(`${label}: not the quest's P2P lead netcode`, st.netcode !== 2, `netcode ${st.netcode}`);
    return true;
}

async function startGame(page, label) {
    await cc(page, 'WasmUiTestStartStage');
    await waitState(page, STATE.game, 90_000);
    await waitFlag(page, 'gameReady', true, 120_000);
    // The player has spawned once a character with an HP value exists and is not dead.
    await waitFor(page, `${label} spawn`, () => { const c = JSON.parse(Module.ccall('WasmUiTestMyCharacterJson', 'string'));
        return c && !c.dead && c.maxHP > 0; }, null, 60_000).catch(() => {});
}

// Sample the player at 20 Hz for PLAY_S seconds: deaths, the lowest HP, max HP.
async function playAndCheck(page, label) {
    const samples = await page.evaluate(async s => {
        const out = [];
        const end = performance.now() + s * 1000;
        while (performance.now() < end) {
            out.push(JSON.parse(Module.ccall('WasmUiTestMyCharacterJson', 'string')));
            await new Promise(r => setTimeout(r, 50));
        }
        return out;
    }, PLAY_S);
    const valid = samples.filter(Boolean);
    const first = valid[0], last = valid[valid.length - 1];
    const deaths = first && last ? last.deaths - first.deaths : -1;
    const deadSamples = valid.filter(x => x.dead).length;
    const detail = `${valid.length} samples, deaths ${deaths}, dead samples ${deadSamples}, ` +
        `HP ${first?.hp}->${last?.hp} (min ${Math.min(...valid.map(x => x.hp))}), max HP ${first?.maxHP}`;
    check(`${label}: the player spawns alive and does not die`,
        valid.length > 0 && deaths === 0 && deadSamples === 0 && first.maxHP > 0 && Math.min(...valid.map(x => x.hp)) > 0, detail);
}

async function leaveGame(page) {
    await cc(page, 'WasmUiTestLeaveBattle');
    await waitState(page, STATE.stage, 60_000);
    await sleep(1500);
}

async function run(browser, url) {
    const page = await openClient(browser, url);
    try {
        await loginWithPassword(page, userId, password);
        await waitState(page, STATE.charSelect, 60_000);
        await waitFlag(page, 'characterSelectionReady', true, 60_000);
        await waitFlag(page, 'selectedCharacterLoaded', true, 180_000);
        await cc(page, 'WasmUiTestSelectCurrentCharacter');
        await waitState(page, STATE.lobby, 60_000);
        await cc(page, 'WasmUiTestCreateStage');
        await waitState(page, STATE.stage, 30_000);
        await sleep(1000);
        log('new room: setting', JSON.stringify(await json(page, 'WasmUiTestStageSettingJson')));

        await startGame(page, 'dm');
        await playAndCheck(page, 'dm (new room)');
        await leaveGame(page);

        await comboType(page, 'training', GAMETYPE.training);
        await startGame(page, 'training');
        await playAndCheck(page, 'training (plain)');
        await leaveGame(page);

        await comboType(page, 'quest', GAMETYPE.quest);
        await startGame(page, 'quest');
        check('quest: the quest game starts', (await json(page, 'WasmGetUiTestStatus')).gameReady === true);
        await leaveGame(page);

        await startGame(page, 'quest again');
        check('quest -> quest: the quest game starts again', (await json(page, 'WasmGetUiTestStatus')).gameReady === true);
        await leaveGame(page);

        await comboType(page, 'quest -> training', GAMETYPE.training);
        await startGame(page, 'quest -> training');
        await playAndCheck(page, 'quest -> training');
        await leaveGame(page);

        await comboType(page, 'quest (2)', GAMETYPE.quest);
        if (await comboType(page, 'quest -> gladiator solo', GAMETYPE.gladSolo)) {
            await startGame(page, 'quest -> gladiator solo');
            await playAndCheck(page, 'quest -> gladiator solo');
            await leaveGame(page);
        }
        await comboType(page, 'quest (3)', GAMETYPE.quest);
        await comboType(page, 'quest -> gladiator team', GAMETYPE.gladTeam);
        await comboType(page, 'gladiator -> quest', GAMETYPE.quest);
        await comboType(page, 'gladiator -> quest -> training', GAMETYPE.training);
        await startGame(page, 'gladiator -> quest -> training');
        await playAndCheck(page, 'gladiator -> quest -> training');
        await leaveGame(page);

        await comboType(page, 'quest (4)', GAMETYPE.quest);
        await comboType(page, 'quest -> deathmatch solo', GAMETYPE.dmSolo);
        await comboType(page, 'quest (5)', GAMETYPE.quest);
        await comboType(page, 'quest -> deathmatch team', GAMETYPE.dmTeam);

        check('no page errors', page.stErrors.length === 0, page.stErrors.slice(0, 3).join(' | '));
    } finally {
        await page.context().close().catch(() => {});
    }
}

if (!WS_SERVER) throw new Error('Set GUNZ_WS_SERVER to your own MatchServer');
if (!userId || !password) throw new Error('Set GUNZ_TEST_ID and GUNZ_TEST_PASSWORD');

const oom0 = oomKills();
let browser, http, env = false;
try {
    const served = await serveBuild(buildDir); http = served.server;
    browser = await chromium.launch({
        headless: true,
        executablePath: process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH || undefined,
        args: ['--no-sandbox', '--disable-setuid-sandbox', '--use-gl=swiftshader', '--enable-webgl'],
    });
    await run(browser, served.url);
} catch (e) {
    const oom = oomKills() > oom0;
    if (e instanceof EnvFailure || oom) { env = true; log(`ENVIRONMENT FAILURE${oom ? ' (OOM kill)' : ''}: ${e.message}`); }
    else { failures.push(`error: ${e.message}`); log('ERROR', e.stack || e.message); }
} finally {
    if (browser) await browser.close().catch(() => {});
    if (http) http.close();
}
console.log('\nSummary');
for (const r of rows) console.log(`${r.ok ? 'PASS' : 'FAIL'}  ${r.name}`);
log(env ? 'ENVIRONMENT FAILURE (re-run)' : failures.length ? `OVERALL FAIL (${failures.join('; ')})` : 'OVERALL PASS');
process.exitCode = env ? 2 : failures.length ? 1 : 0;
