# Browser UI regression harness

Build a test-only client, then run the startup resize scenario:

```bash
EXTRA_CMAKE_ARGS='-DGUNZ_UI_TEST_HARNESS=ON' ./build-wasm-client.sh
cd tests/ui
npm install
npm run startup-resize
```

The scenario launches headless Chromium with SwiftShader, starts a local static server for `build/`, caches streamed game assets in `.asset-cache/`, and writes screenshots plus run metadata to `artifacts/`. It verifies startup and a 1280×720 → 1920×1080 → 1024×768 resize cycle. It does not claim to verify the post-login UI; that scenario requires the isolated MatchServer test fixture.

Run the focused browser keybind regression without a MatchServer or credentials:

```bash
EXTRA_CMAKE_ARGS='-DGUNZ_UI_TEST_HARNESS=ON' ./build-wasm-client.sh
cd tests/ui
npm run keybind-input
```

It exercises the browser keyboard callback and DirectInput queue for Tab, Escape,
F9, Scroll Lock, and synthetic layout-specific browser codes. F11, F12, and
Print Screen remain subject to browser or OS-reserved shortcuts outside the page.

`GUNZ_UI_TEST_HARNESS` is off by default. It exposes status probes and narrowly scoped
input helpers used by the browser audit, and skips the presentation-only login and
character-selection intro sequences; normal client builds do not include this API.

Optional environment variables:

- `GUNZ_BUILD_DIR`: client build directory; defaults to `../../build`.
- `PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH`: explicit Chromium path.
- `GUNZ_UI_ARTIFACT_DIR`: output directory; defaults to `artifacts`.
- `GUNZ_ASSET_CACHE_DIR`: local asset mirror; defaults to `.asset-cache`.

To run the authenticated visual audit, start `MatchServer-ws` from `/workspace/ogz-server`, then provide a test account without storing its credentials in the repository:

```bash
GUNZ_TEST_ID=... GUNZ_TEST_PASSWORD=... npm run authenticated-visual-audit
```

For the two-client TDM audit, also set `GUNZ_TDM_TEST_ID` and
`GUNZ_TDM_TEST_PASSWORD`. The runner reads all four variables from the local,
git-ignored `tests/ui/.env.local` by default (plain `NAME=value` lines, for
example `GUNZ_TEST_ID=...`); use `GUNZ_TEST_CREDENTIALS_FILE` to select another
local file. Values in that file override the environment; without the file, the
variables must already be set. Keep passwords out of tracked files and record
new test accounts in that local credentials file.

### Logging in without the login UI

Scenarios that are not about the login screen can log in through the harness
instead of typing into the overlay inputs and clicking canvas widgets:

```js
import { loginWithPassword } from './login-harness.mjs';

await loginWithPassword(page, userId, password); // after status.ready
await waitFor(page, (current) => current.state === 7); // wait for character select
```

The helper calls `WasmUiTestLoginWithPassword`, which fills the form and runs
the production `LoginOK` listener. It first waits for
`status.backgroundAssetsReady`, because logging in without UI delays can reach
the character-select preview before its model archives are mounted. It resolves
once the request is issued, so still wait for the post-login state. Because test builds connect straight to the
`ws_server` URL, the hook picks a server entry (adding a placeholder if the list
is empty) and marks it live. Keep driving the real inputs in scenarios that
verify the login UI itself, such as `authenticated-visual-audit`.

For faster checks after lobby, shop, or dialog changes, run the lobby scenario.
It stops before stage creation and gameplay; the default audit remains the full
end-to-end path.

```bash
npm run authenticated-visual-audit:lobby
```

Set `GUNZ_UI_PROFILE=fast` to retain 16:9, portrait, modal, and real-pointer
captures while skipping the redundant wide and 4:3 captures. Use the default
`full` profile before merging responsive-layout changes.

Successful runs print a compact capture count. Full metadata is written to
`artifacts/result.json`.

### Character-select mesh-load race

`mesh-load-race.mjs` reproduces the hang where the character-select preview
requests an equipment `.elu` before the background parts archive
(`Model/*_ogz.mrs`) is mounted. It holds that archive back (default 45 s),
logs in without waiting for `backgroundAssetsReady`, then enters the lobby,
creates a stage, starts and leaves a game. It fails if the page stops answering
`page.evaluate` for 15 s or a state is not reached. It needs the isolated
MatchServer and a test account whose character wears parts from the parts
archives (a character with only default parts never triggers the race):

```bash
GUNZ_TEST_ID=... GUNZ_TEST_PASSWORD=... npm run mesh-load-race
```

Set `GUNZ_WS_SERVER` for a non-default MatchServer URL and
`GUNZ_PARTS_DELAY_MS` to change the hold-back time.
