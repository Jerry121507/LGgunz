#include "stdafx.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <ctime>
#include <cstring>
#ifdef R_OK
#undef R_OK
#endif

#include "RealSpace2.h"
#include "RMeshMgr.h"
#include "RMesh.h"
#include "RVisualMesh.h"
#ifdef R_OK
#undef R_OK
#endif
#include "Mint.h"
#include "Mint4Gunz.h"
#include "MResourceManager.h"
#include "MLabel.h"
#include "MBmLabel.h"
#include "MIDLResource.h"
#include "MListBox.h"
#include "MTabCtrl.h"
#include "MMatchStageSetting.h"
#include "ZStageSetting.h"
#include "ZApplication.h"
#include "ZGameInterface.h"
#include "MapQuality.h"
#include "LocalHands.h"
#include "ZInterfaceListener.h"
#include "ZGame.h"
#include "ZMyCharacter.h"
#include "ZQuest.h"
#include "ZCombatInterface.h"
#include "ZObserver.h"
#include "ZRuleDuel.h"
#include "MResourceManager.h"
#include "ZScreenEffectManager.h"
#include "ZGameClient.h"
#include "ZPlayerListBox.h"
#include "ZServerView.h"
#include "ZActionKey.h"
#include "MClient.h"
#include "AssetLoader.h"

static bool localPractice = false;

extern "C" {
    // Forward declaration for the C++ function that will be called from JS
    // Forward declaration for the C++ function that will be called from JS
    void _OnWorkerMessage(void* data, int size);
    void WasmCreateAccount(const char* id, const char* password, const char* email);
    
    // Globals for Synchronization
    bool g_bClientReady = false;
    bool g_bServerReady = false;
    bool g_bConnectedAndProcessed = false;

    // Called when the worker sends 'ready'
    EMSCRIPTEN_KEEPALIVE
    void OnWorkerReady() {
        mlog("WasmMain: Worker Ready signal received. Setting ServerReady flag.\n");
        g_bServerReady = true;
    }
}

// Handler for C++ to receive messages from Worker
extern "C" EMSCRIPTEN_KEEPALIVE
void OnWorkerMessage(void* data, int len) {
    if (MClient::GetInstance()) {
        MClient::GetInstance()->OnWorkerRecv((char*)data, len);
    }
}

// JS Bridge Implementation
EM_JS(void, js_ConnectMatchServerWorker, (), {
    if (window.matchServerWorker) return;
    console.log("Connecting to MatchServer Worker...");
    
    // Use the wrapper script
    window.matchServerWorker = new Worker("MatchServerWorker.js");
    
    window.matchServerWorker.onmessage = function(e) {
        var msg = e.data;
        
        // Handle Log Messages
        if (msg.type === 'stdout') {
            console.log("[MatchServer] " + msg.text);
            return;
        }
        if (msg.type === 'stderr') {
            console.error("[MatchServer] " + msg.text);
            return;
        }
        if (msg.type === 'ready') {
            console.log("[MatchServer] Ready signal received.");
            _OnWorkerReady();
            return;
        }

        // Handle Packet Data
        // Expecting { type: 'data', data: Uint8Array } or raw Uint8Array
        var packetData = msg;
        if (msg && msg.data && (msg.data instanceof Uint8Array || msg.data instanceof ArrayBuffer)) {
             packetData = msg.data;
        } else if (msg && msg.type === 'data' && msg.data) {
             packetData = msg.data;
        }

        if (packetData && (packetData instanceof Uint8Array || packetData instanceof ArrayBuffer)) {
            var uint8Array = new Uint8Array(packetData);
            var numBytes = uint8Array.length;

            // Check prefix byte to route TCP vs UDP
            if (numBytes > 0 && uint8Array[0] === 0x02) {
                // UDP response: skip prefix byte, route to WasmNet_OnRecvUDP
                var udpPayload = uint8Array.subarray(1);
                var udpSize = udpPayload.length;
                var udpPtr = _malloc(udpSize);
                HEAPU8.set(udpPayload, udpPtr);
                // Use 127.0.0.1 (0x0100007F) and locator port
                _WasmNet_OnRecvUDP(0x0100007F, 8900, udpPtr, udpSize);
                _free(udpPtr);
            } else {
                // TCP response: route to OnWorkerMessage (existing path)
                var dataPtr = _malloc(numBytes);
                HEAPU8.set(uint8Array, dataPtr);
                _OnWorkerMessage(dataPtr, numBytes);
                _free(dataPtr);
            }
        } else {
            // console.log("Worker recieved unknown message format:", msg);
        }
    };
    
    window.matchServerWorker.onerror = function(e) {
        console.error("MatchServer Worker Error:", e);
    };
});

#include "ZPost.h"
#include "ZShop.h"

// Declare libsodium function for use in WasmMain.cpp
extern "C" int crypto_generichash_blake2b(unsigned char *out, size_t outlen,
    const unsigned char *in, unsigned long long inlen,
    const unsigned char *key, size_t keylen);

extern "C" EMSCRIPTEN_KEEPALIVE void WasmCreateAccount(const char* id, const char* password, const char* email) {
    if (!id || !password || !email) return;
    mlog("WasmCreateAccount: Creating account '%s'...\n", id);

    unsigned char hashed_password[32]; // 32 bytes (crypto_generichash_blake2b_BYTES)

    // This will use the bypass stub in WasmStubs.cpp to copy plaintext 'password' into 'hashed_password'
    // when in worker mode.
    crypto_generichash_blake2b(hashed_password, sizeof(hashed_password),
        (const unsigned char *)password, strlen(password), NULL, 0);

    mlog("WasmCreateAccount: Dispatching ZPostCreateAccount with 32-byte password field\n");

    // ZPostCreateAccount takes (user, hashed_password_ref, email)
    ZPostCreateAccount(id, hashed_password, email);
}

EM_JS(void, js_SendToMatchServerWorker, (void* data, int size), {
    if (!window.matchServerWorker) {
        console.error("Worker not connected!");
        return;
    }
    var dataArray = HEAPU8.subarray(data, data + size);
    // Add 1-byte prefix (0x01 for TCP) as expected by MatchServer
    var payload = new Uint8Array(dataArray.length + 1);
    payload[0] = 1; // TCP Prefix
    payload.set(dataArray, 1);
    
    window.matchServerWorker.postMessage(payload, [payload.buffer]);
});

EM_JS(void, js_SendUDPToMatchServerWorker, (u32 ip, u16 port, void* data, int size), {
    if (!window.matchServerWorker) {
        console.error("Worker not connected for UDP!");
        return;
    }

    // Build packet: [prefix:0x02][ip:4bytes][port:2bytes][payload]
    var dataArray = HEAPU8.subarray(data, data + size);
    var totalSize = 1 + 4 + 2 + size;
    var payload = new Uint8Array(totalSize);

    // Prefix (0x02 for UDP)
    payload[0] = 2;

    // IP (4 bytes, little-endian)
    payload[1] = (ip >> 0) & 0xFF;
    payload[2] = (ip >> 8) & 0xFF;
    payload[3] = (ip >> 16) & 0xFF;
    payload[4] = (ip >> 24) & 0xFF;

    // Port (2 bytes, little-endian)
    payload[5] = (port >> 0) & 0xFF;
    payload[6] = (port >> 8) & 0xFF;

    // Payload
    payload.set(dataArray, 7);

    window.matchServerWorker.postMessage(payload, [payload.buffer]);
});

extern "C" {
    EM_JS(void, js_SignalWorkerConnect, (), {
        if (window.matchServerWorker) {
            window.matchServerWorker.postMessage({ type: 'connect' });
        }
    });

    // Send 'disconnect' to the Worker's server to reset client 100 state before reconnect.
    // The Worker processes messages in order, so 'disconnect' arrives before 'connect'.
    EM_JS(void, js_DisconnectWorkerClient, (), {
        if (window.matchServerWorker) {
            window.matchServerWorker.postMessage({ type: 'disconnect' });
        }
    });
}


#include "MTCPSocket.h"
#include "MDebug.h"
#include "ZDirectInput.h"
#include "ZInput.h"
#include "ZConfiguration.h"
#include "ZInitialLoading.h"
#include "MMatchNotify.h"
#include "RGMain.h"
#include "MEdit.h" // For UpdateTextInput casting
#include "MComboBox.h"

#ifdef R_OK
#undef R_OK
#endif

using namespace RealSpace2;

// Global Singletons
ZApplication    g_App;
Mint4Gunz       g_Mint;
ZDirectInput    g_DInput;
ZInput*         g_pInput = nullptr;
MDrawContextR2* g_pDC = nullptr;
MFontR2*        g_pDefFont = nullptr;


// Win32 Constants for WASM
#define WM_USER                         0x0400
#define WM_CLOSE                        0x0010
#define WM_LBUTTONDOWN                  0x0201
#define WM_LBUTTONUP                    0x0202
#define WM_RBUTTONDOWN                  0x0204
#define WM_RBUTTONUP                    0x0205
#define WM_MOUSEMOVE                    0x0200
#define WM_KEYDOWN                      0x0100
#define WM_KEYUP                        0x0101
#define WM_CHAR                         0x0102
#define WM_MBUTTONDOWN                  0x0207
#define WM_MBUTTONUP                    0x0208
#define WM_MOUSEWHEEL                   0x020A

#include <deque>
struct WasmMessage {
    UINT Msg;
    WPARAM wParam;
    LPARAM lParam;
};
static std::deque<WasmMessage> g_WasmMessageQueue;

BOOL PostMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
    if (Msg == WM_CHANGE_GAMESTATE) {
        mlog("WasmPostMessage: WM_CHANGE_GAMESTATE to %d\n", (int)wParam);
    }
    g_WasmMessageQueue.push_back({ Msg, wParam, lParam });
    return TRUE;
}

// Helper to inject events into Mint
void InjectWin32Message(UINT message, WPARAM wParam, LPARAM lParam) {
    // ProcessEvent expectation: (HWND, msg, wparam, lparam)
    // HWND is ignored in Mint's generic implementation or we pass nullptr
    g_Mint.ProcessEvent(nullptr, message, wParam, lParam);
}

// Logic Scale Helper
void ScaleMouseCoordinates(long physicalX, long physicalY, int& outX, int& outY) {
    double cssWidth, cssHeight;
    emscripten_get_element_css_size("#canvas", &cssWidth, &cssHeight);

    if (cssWidth > 0 && cssHeight > 0) {
        // Map CSS pixel coordinates to game's logical resolution
        float scaleX = (float)RGetScreenWidth() / (float)cssWidth;
        float scaleY = (float)RGetScreenHeight() / (float)cssHeight;
        outX = (int)(physicalX * scaleX);
        outY = (int)(physicalY * scaleY);
    } else {
        outX = (int)physicalX;
        outY = (int)physicalY;
    }
}

RMODEPARAMS     g_ModeParams = { 800, 600, FullscreenType::Windowed, D3DFMT_X8R8G8B8 };

// Helper to parse URL query params
EM_JS(int, js_CheckWorkerMode, (), {
    const urlParams = new URLSearchParams(window.location.search);
    const serverMode = urlParams.get('server_mode');
    if (serverMode === 'local' || serverMode === 'websocket') return 0;
    if (serverMode === 'worker') return 1;
    return 1; // default: worker
});

// Target internal resolution computed by the shell from the browser viewport,
// scaled by devicePixelRatio / render_scale. Returns 0 if the helper is missing.
EM_JS(int, js_GetTargetCanvasWidth, (), {
    if (window['gunzGetTargetResolution']) return window['gunzGetTargetResolution']()[0];
    return 0;
});
EM_JS(int, js_GetTargetCanvasHeight, (), {
    if (window['gunzGetTargetResolution']) return window['gunzGetTargetResolution']()[1];
    return 0;
});

// EM_JS overlay helper (Closure Compiler safe)
EM_JS(void, js_overlay_sync_widget, (uintptr_t ptr, int x, int y, int w, int h, const char* text, int isPassword, int isFocus, int logicalW, int logicalH), {
    if (window.overlayManager) {
        window.overlayManager.syncWidget(ptr, x, y, w, h, UTF8ToString(text), isPassword, isFocus, logicalW, logicalH);
    }
});

// Forward Declarations
RRESULT OnCreate(void* pParam);
RRESULT OnUpdate(void* pParam);
RRESULT OnRender(void* pParam);
RRESULT OnDestroy(void* pParam);
RRESULT OnInvalidate(void* pParam);
RRESULT OnRestore(void* pParam);
extern "C" void WasmResizeDisplay(int width, int height);

// Input Callbacks
EM_BOOL key_callback(int eventType, const EmscriptenKeyboardEvent *e, void *userData);
EM_BOOL mouse_callback(int eventType, const EmscriptenMouseEvent *e, void *userData);
EM_BOOL wheel_callback(int eventType, const EmscriptenWheelEvent *e, void *userData);
EM_BOOL pointerlockchange_callback(int eventType, const EmscriptenPointerlockChangeEvent *e, void *userData);
EM_BOOL pointerlockerror_callback(int eventType, const void *reserved, void *userData);

// Traversal for Text Overlay Pool
void SyncWidget(MWidget* pWidget, MWidget* pFocused, int depth = 0) {
    if (!pWidget || !pWidget->IsVisible() || depth > 32) return;

    // Check if it's an Edit widget
    if (pWidget->GetClassName() && strcmp(pWidget->GetClassName(), MINT_EDIT) == 0) {
        MEdit* pEdit = (MEdit*)pWidget;
        MRECT r = pEdit->GetScreenRect();
        const char* text = pEdit->GetText();
        bool isPassword = pEdit->IsPasswordField();
        bool isFocus = (pWidget == pFocused);

        js_overlay_sync_widget((uintptr_t)pEdit, r.x, r.y, r.w, r.h, text, isPassword, isFocus,
            RGetScreenWidth(), RGetScreenHeight());
    }

    int nChildren = pWidget->GetChildCount();
    for (int i = 0; i < nChildren; i++) {
        SyncWidget(pWidget->GetChild(i), pFocused, depth + 1);
    }
}

void SyncAllEditWidgets() {
    EM_ASM({ if(window.overlayManager) window.overlayManager.beginSync(); });

    MWidget* pMainFrame = g_Mint.GetMainFrame();
    MWidget* pFocused = MWidget::GetFocusedWidget();
    if (pMainFrame) {
        // If a modal dialog is active, only sync its subtree so that
        // HTML overlays (e.g. chat input) behind the modal are hidden.
        MWidget* pExclusive = pMainFrame->FindExclusiveDescendant();
        SyncWidget(pExclusive ? pExclusive : pMainFrame, pFocused);
    }

    EM_ASM({ if(window.overlayManager) window.overlayManager.endSync(); });
}

// Initialization State Machine
// WASM cannot show intermediate rendering during synchronous init.
// We split init into phases, yielding to the browser between each so
// the loading screen actually appears on the canvas.
enum WasmInitPhase {
    WASM_INIT_SHOW_LOADING,  // Setup + draw loading screen (browser paints it next frame)
    WASM_INIT_FETCH_ASSETS,  // Download deferred MRS files during loading screen
    WASM_INIT_APP_CREATE,    // Heavy init: g_App.OnCreate()
    WASM_INIT_FINALIZE,      // Loading screen 100%, release, transition
    WASM_INIT_DONE           // Normal game loop
};
static WasmInitPhase g_initPhase = WASM_INIT_SHOW_LOADING;

// Assets to download during loading screen (blocks startup)
struct DeferredAsset {
    const char* remotePath;
    const char* memfsPath;
    const char* archiveName;
};

// Phase 1: Required before g_App.OnCreate() — blocks loading screen.
// man-base/woman-base contain skeleton, default parts, and animations only.
// Use the map selected by the offline host. Web launches still default to Town.
static char localName[32] = "Town";
static char localPath[64], localPrefix[64];
EM_JS(void, ReadLocalMap, (char* dst), {
    var name = new URLSearchParams(location.search).get("map") || "Town";
    if (/^[A-Za-z0-9_-][A-Za-z0-9_ -]*$/.test(name) && name.length <= 31)
        stringToUTF8(name, dst, 32);
});
static const DeferredAsset BLOCKING_ASSETS[] = {
    {localPath, localPath, localPrefix},
    {"Interface/loadable_lmc.mrs",          "Interface/loadable.mrs",  "Interface/loadable"},
    {"sfx_ogz.mrs",                         "sfx.mrs",                 "sfx"},
    {"model_ogz.mrs",                       "model.mrs",               "model"},
    {"Interface/Login_lmc.mrs",             "Interface/Login.mrs",     "Interface/Login"},
    {"Sound/effect_ogz_opus_v2.mrs",        "Sound/effect.mrs",        "Sound/effect"},
    {"Model/man-base.mrs",                  "Model/man.mrs",           "Model/man"},
    {"Model/woman-base.mrs",                "Model/woman.mrs",         "Model/woman"},
};
static const int BLOCKING_ASSETS_COUNT = sizeof(BLOCKING_ASSETS) / sizeof(BLOCKING_ASSETS[0]);

// Read equipment archives together with the base models on every start.
static const DeferredAsset BACKGROUND_ASSETS[] = {
    {"Model/man_ogz.mrs",                   "Model/man-parts.mrs",     "Model/man"},
    {"Model/woman_ogz.mrs",                 "Model/woman-parts.mrs",   "Model/woman"},
};
static bool g_bgAssetsCached = false;

// Keep the app's display link in sync with ProMotion. The standalone host
// supplies a target rate. Other web builds retain their original rAF timing.
static bool LocalFrameDue() {
    const int rate = EM_ASM_INT({
        var prefs = window['gunzPrefs'];
        return prefs ? prefs['frameRate'] | 0 : 0;
    });
    if (rate != 60 && rate != 120) return true;

    static double deadline = 0.0;
    static int previousRate = 0;
    const double now = emscripten_get_now();
    const double interval = 1000.0 / rate;
    // Keep an absolute deadline to avoid rounding a 16.66 ms frame up to
    // three 120 Hz ticks. Discard missed frames after stalls or focus changes.
    if (previousRate != rate || now > deadline + interval) {
        deadline = now;
        previousRate = rate;
    }
    if (now < deadline - interval * 0.25) return false;
    deadline += interval;
    return true;
}

// Frame Loop
void WasmMainLoop() {
    // ── Phased Initialization ──
    // Each phase returns immediately so the browser can paint the canvas.
    if (g_initPhase != WASM_INIT_DONE) {
        switch (g_initPhase) {

        case WASM_INIT_SHOW_LOADING: {
            mlog("WasmMainLoop: INIT phase - showing loading screen\n");

            // Early init: device, input, font, Mint (all fast)
            if (js_CheckWorkerMode()) {
                MClient::SetUseWorker(true);
            } else {
                MClient::SetUseWorker(false);
            }

            GetRGMain().OnCreateDevice();

            g_DInput.Create(nullptr, FALSE, FALSE);
            g_pInput = new ZInput(&g_DInput);

            g_pDefFont = new MFontR2;
            if (!g_pDefFont->Create("Default", "font/tahoma.ttf", 9, 1.0f)) {
                mlog("WasmMain: Failed to create default font\n");
            }
            g_pDefFont->m_bScaleByResolution = true;

            g_pDC = new MDrawContextR2(RGetDevice());
            g_Mint.Initialize(g_ModeParams.nWidth, g_ModeParams.nHeight, g_pDC, g_pDefFont);

            // Setup the GunZ loading screen
            const float loadingWidth = min((float)RGetScreenWidth(), RGetScreenHeight() * 4.0f / 3.0f);
            const float loadingHeight = loadingWidth * 3.0f / 4.0f;
            ZGetInitialLoading()->Initialize(1,
                (RGetScreenWidth() - loadingWidth) * 0.5f,
                (RGetScreenHeight() - loadingHeight) * 0.5f,
                loadingWidth, loadingHeight, 0, 0, 1024, 768);

            bool bBgOk = ZGetInitialLoading()->AddBitmap(0, "Interface/Default/LOADING/loading_adult.webp");
            bool bBarOk = ZGetInitialLoading()->AddBitmapBar("Interface/Default/LOADING/loading.webp");
            mlog("WasmMain: Loading screen textures - bg=%s, bar=%s\n",
                bBgOk ? "OK" : "FAILED", bBarOk ? "OK" : "FAILED");

            ZGetInitialLoading()->SetPercentage(0.0f);
            ZGetInitialLoading()->SetLoadingStr("Loading assets...");

            // Draw with bFlip=false — RFlip() calls RClear() which wipes the framebuffer
            // before the browser can composite. Leave content in framebuffer and let
            // the browser paint it when we yield.
            ZGetInitialLoading()->Draw(MODE_DEFAULT, 0, false);
            if (RGetDevice())
                RGetDevice()->Present(NULL, NULL, NULL, NULL);  // Canvas sync

            ReadLocalMap(localName);
            snprintf(localPrefix, sizeof(localPrefix), "Maps/%s", localName);
            snprintf(localPath, sizeof(localPath), "%s.mrs", localPrefix);
            for (char* p = localPath + 5; *p; ++p) *p = tolower(*p);
            // Start deferred asset downloads
            auto& loader = AssetLoader::Get();
            loader.Reset();

            char baseUrl[256];
            AssetLoader::GetAssetBaseUrl(baseUrl, sizeof(baseUrl));

            mlog("WasmMain: Starting blocking asset downloads (%d files)...\n", BLOCKING_ASSETS_COUNT);
            for (int i = 0; i < BLOCKING_ASSETS_COUNT; i++) {
                char url[512];
                snprintf(url, sizeof(url), "%s%s", baseUrl, BLOCKING_ASSETS[i].remotePath);
                loader.Fetch(url, BLOCKING_ASSETS[i].memfsPath);
            }

            for (const auto& asset : BACKGROUND_ASSETS) {
                char url[512];
                snprintf(url, sizeof(url), "%s%s", baseUrl, asset.remotePath);
                loader.Fetch(url, asset.memfsPath);
            }

            g_initPhase = WASM_INIT_FETCH_ASSETS;
            return; // Yield to browser → loading screen becomes visible
        }

        case WASM_INIT_FETCH_ASSETS: {
            auto& loader = AssetLoader::Get();

            if (!loader.IsAllComplete()) {
                // Update loading screen progress (0-70% for asset download)
                float pct = loader.GetProgress() * 70.0f;
                ZGetInitialLoading()->SetPercentage(pct);

                char statusBuf[128];
                snprintf(statusBuf, sizeof(statusBuf), "Loading assets... (%d/%d)",
                    loader.GetTotalCount() - loader.GetPendingCount(),
                    loader.GetTotalCount());
                ZGetInitialLoading()->SetLoadingStr(statusBuf);
                ZGetInitialLoading()->Draw(MODE_DEFAULT, 0, false);
                if (RGetDevice()) RGetDevice()->Present(NULL, NULL, NULL, NULL);
                return; // yield, poll again next frame
            }

            // All local archives ready — CacheArchive each
            mlog("WasmMain: Blocking assets downloaded. Caching %d archives...\n", BLOCKING_ASSETS_COUNT);
            for (int i = 0; i < BLOCKING_ASSETS_COUNT; i++) {
                const auto& asset = BLOCKING_ASSETS[i];
                g_App.GetFileSystem()->CacheArchiveFrom(asset.archiveName, asset.memfsPath);
            }

            for (const auto& asset : BACKGROUND_ASSETS)
                g_App.GetFileSystem()->CacheArchiveFrom(asset.archiveName, asset.memfsPath);
            g_bgAssetsCached = true;

            ZGetInitialLoading()->SetPercentage(75.0f);
            ZGetInitialLoading()->SetLoadingStr("Initializing...");
            ZGetInitialLoading()->Draw(MODE_DEFAULT, 0, false);
            if (RGetDevice()) RGetDevice()->Present(NULL, NULL, NULL, NULL);

            g_initPhase = WASM_INIT_APP_CREATE;
            return; // yield before heavy init
        }

        case WASM_INIT_APP_CREATE: {
            mlog("WasmMainLoop: INIT phase - creating application\n");

            // Heavy initialization — browser freezes here but loading screen is visible
            ZLoadingProgress appLoading("application");
            if (!g_App.OnCreate(&appLoading)) {
                mlog("WasmMain: g_App.OnCreate failed\n");
            }

            // Reposition UI widgets for current resolution (matches main.cpp post-OnCreate)
            ZGetOptionInterface()->Resize(g_ModeParams.nWidth, g_ModeParams.nHeight);

            // Register default keys
            for (int i = 0; i < ZACTION_COUNT; i++) {
                ZACTIONKEYDESCRIPTION& keyDesc = ZGetConfiguration()->GetKeyboard()->ActionKeys[i];
                g_pInput->RegisterActionKey(i, keyDesc.nVirtualKey);
                if (keyDesc.nVirtualKeyAlt != -1)
                    g_pInput->RegisterActionKey(i, keyDesc.nVirtualKeyAlt);
            }

            g_bClientReady = true;
            mlog("WasmMain: Application created. ClientReady flag set.\n");

            ZGetInitialLoading()->SetPercentage(100.f);
            ZGetInitialLoading()->SetLoadingStr("Complete");
            ZGetInitialLoading()->Draw(MODE_DEFAULT, 0, false);
            if (RGetDevice())
                RGetDevice()->Present(NULL, NULL, NULL, NULL);

            g_initPhase = WASM_INIT_FINALIZE;
            return; // Yield to browser → 100% loading screen visible
        }

        case WASM_INIT_FINALIZE: {
            mlog("WasmMainLoop: INIT phase - finalize\n");
            ZGetInitialLoading()->Release();

            // Enter the existing standalone test after releasing the startup screen.
            const bool local = EM_ASM_INT({ return new URLSearchParams(location.search).get('server_mode') === 'local' ? 1 : 0; });
            localPractice = local;
            if (local) {
                char command[64];
                snprintf(command, sizeof(command), "game \"%s\"", localName);
                g_App.ParseArguments(command);
            }
            g_App.SetInitialState();
            if (local) {
                EM_ASM({
                    if (window['localGameReady']) window['localGameReady'](!!$0);
                }, int(g_pGame && g_pGame->m_pMyCharacter));
            }
            g_initPhase = WASM_INIT_DONE;

            // Catch up with any window resize that happened during init
            // (WasmResizeDisplay ignores calls until this phase is reached)
            {
                int nTargetW = js_GetTargetCanvasWidth();
                int nTargetH = js_GetTargetCanvasHeight();
                if (nTargetW > 0 && nTargetH > 0)
                    WasmResizeDisplay(nTargetW, nTargetH);
            }
            return;
        }

        default:
            break;
        }
        return;
    }

    // ── Normal Game Loop ──

    if (!LocalFrameDue()) return;

    // 0b. Process Deferred Messages (always, even during map download for pings etc.)
    while (!g_WasmMessageQueue.empty()) {
        WasmMessage msg = g_WasmMessageQueue.front();
        g_WasmMessageQueue.pop_front();

        if (msg.Msg == WM_CHANGE_GAMESTATE) {
            mlog("WasmMainLoop: Processing WM_CHANGE_GAMESTATE to %d\n", (int)msg.wParam);
            if (ZApplication::GetGameInterface()) {
                ZApplication::GetGameInterface()->SetState((GunzState)msg.wParam);
            }
        }
    }

    // Map download polling: skip normal Update/Draw if download in progress.
    // This is AFTER message processing so that OnGameCreate (triggered by state change)
    // can set up the download state on the same frame.
    if (auto* gi = ZApplication::GetGameInterface()) {
        if (gi->IsWaitingForMapDownload()) {
            gi->PollMapDownload();  // Draw(bFlip=false) leaves loading screen in framebuffer
            if (RGetDevice())
                RGetDevice()->Present(NULL, NULL, NULL, NULL);  // Canvas sync
            return;  // Yield to browser — browser composites the framebuffer
        }
    }

    // 1. Update Game Logic
    if (g_pInput) g_pInput->Update();
    g_App.OnUpdate();

    // 1.1 Sync UI Overlays
    SyncAllEditWidgets();

    // 2. Rendering
    if (RGetDevice()) {
        // Clear Target and ZBuffer using the current clear colour (set by
        // ZWorldManager::SetCurrent / ZWorld::Draw to match the fog colour).
        // Previously this hard-coded 0xFF000000 (black), which caused the sky
        // to appear black even when fog was active.
        RClear();

        if (SUCCEEDED(RGetDevice()->BeginScene())) {

            // Draw Game (UI, World, etc.)
            g_App.OnDraw();

            RGetDevice()->EndScene();
        }

        // Present to Screen
        RGetDevice()->Present(NULL, NULL, NULL, NULL);
        EM_ASM({ if (window['localFrame']) window['localFrame'](); });

#ifndef _PUBLISH
        // Update FPS counter (normally done in RFlip, which WASM skips)
        {
            static u64 s_lastFPSTime = 0;
            static int s_lastFrameCount = 0;
            g_nFrameCount++;
            auto currentTime = GetGlobalTimeMS();
            if (s_lastFPSTime == 0) s_lastFPSTime = currentTime;
            if (s_lastFPSTime + 1000 < currentTime) {
                g_fFPS = (g_nFrameCount - s_lastFrameCount) * 1000.f /
                    (float)(currentTime - s_lastFPSTime);
                s_lastFPSTime = currentTime;
                s_lastFrameCount = g_nFrameCount;
            }
        }
#endif
    }

    // 3. Late Binding: Check for Server/Client readiness and Connect
    if (g_bClientReady && g_bServerReady && !g_bConnectedAndProcessed) {
        g_bConnectedAndProcessed = true;
        mlog("WasmMain: Both Client and Server Ready. Triggering Connection and Account Creation.\n");

        // Connect
        if (MClient::GetInstance()) {
            char szHost[] = "127.0.0.1";
            MClient::GetInstance()->Connect(szHost, 6000);
        }

        // Create Account
        WasmCreateAccount("test", "test", "test@test.com");
    }
}

// RealSpace2 Callbacks
// NOTE: Actual initialization has been moved to WasmMainLoop's state machine
// so the loading screen can render between phases. This callback is registered
// with RSetFunction but no longer called directly from main().
RRESULT OnCreate(void* pParam) {
    mlog("WasmMain::OnCreate (no-op, init handled by state machine)\n");
    return R_OK;
}

RRESULT OnUpdate(void* pParam) {
    return R_OK;
}

RRESULT OnRender(void* pParam) {
    g_App.OnDraw();
    return R_OK;
}

RRESULT OnDestroy(void* pParam) {
    g_App.OnDestroy();
    g_Mint.Finalize();
    SAFE_DELETE(g_pInput);
    g_DInput.Destroy();
    return R_OK;
}

// Device reset (runtime resolution change) callbacks — mirrors main.cpp
RRESULT OnInvalidate(void* pParam) {
    MBitmapR2::m_dwStateBlock = NULL;
    g_App.OnInvalidate();
    return R_OK;
}

RRESULT OnRestore(void* pParam) {
    for (int i = 0; i < MBitmapManager::GetCount(); i++) {
        MBitmapR2* pBitmap = (MBitmapR2*)MBitmapManager::Get(i);
        pBitmap->OnLostDevice();
    }
    g_App.OnRestore();
    return R_OK;
}

// Runtime resolution change, called from JS on (debounced) window resize.
// Runs the same sequence as ZOptionInterface::TestScreenResolution.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmResizeDisplay(int width, int height) {
    if (!g_bClientReady || g_initPhase != WASM_INIT_DONE) {
        mlog("WasmResizeDisplay: ignored (init not complete)\n");
        return;
    }

    if (width < 640) width = 640;
    if (height < 480) height = 480;
    if (width > 4096) width = 4096;
    if (height > 4096) height = 4096;

    if (width == RGetScreenWidth() && height == RGetScreenHeight())
        return;

    mlog("WasmResizeDisplay: %dx%d -> %dx%d\n",
        RGetScreenWidth(), RGetScreenHeight(), width, height);

    // Record the outgoing resolution so ResizeWidgetRecursive rescales
    // programmatically laid out (non-IDL) widgets by the correct ratio
    ZGetOptionInterface()->SetOldScreenResolution(RGetScreenWidth(), RGetScreenHeight());

    RMODEPARAMS params = { width, height, FullscreenType::Windowed, D3DFMT_X8R8G8B8 };
    RResetDevice(&params);
    g_ModeParams = params;

    Mint::GetInstance()->SetWorkspaceSize(width, height);
    Mint::GetInstance()->GetMainFrame()->SetSize(width, height);
    ZGetOptionInterface()->Resize(width, height);
}

// Current internal (logical) resolution, queried by shell JS for overlay scaling
extern "C" EMSCRIPTEN_KEEPALIVE int WasmGetLogicalWidth()  { return RGetScreenWidth(); }
extern "C" EMSCRIPTEN_KEEPALIVE int WasmGetLogicalHeight() { return RGetScreenHeight(); }

#if defined(GUNZ_UI_TEST_HARNESS)
// Startup and display state for browser UI regression tests. Keep this unavailable
// in normal builds; it must never become a general state transition API.
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmGetUiTestStatus()
{
    static char status[1024];
    ZGameInterface* gameInterface = ZApplication::GetGameInterface();
    const int gameState = gameInterface ? static_cast<int>(gameInterface->GetState()) : static_cast<int>(GUNZ_NA);
    MWidget* charSelect = gameInterface ? gameInterface->GetIDLResource()->FindWidget("CS_SelectChar") : nullptr;
    bool characterSelectionReady = charSelect && charSelect->IsEnable();
    for (MWidget* widget = charSelect; characterSelectionReady && widget; widget = widget->GetParent())
        characterSelectionReady = widget->IsVisible();
    const int selectedCharacter = ZCharacterSelectView::GetSelectedCharacter();
    const bool selectedCharacterLoaded = gameInterface && gameInterface->GetCharacterSelectView() &&
        selectedCharacter >= 0 && selectedCharacter < 4 &&
        ZCharacterSelectView::m_CharInfo[selectedCharacter].m_bLoaded;
    const bool ready = g_bClientReady && g_initPhase == WASM_INIT_DONE;
    const bool gameReady = gameInterface && gameInterface->IsGameReady();
    const bool menuVisible = gameInterface && gameInterface->IsMenuVisible();
    const bool scoreboardVisible = gameInterface && gameInterface->GetCombatInterface() &&
        gameInterface->GetCombatInterface()->IsShowScoreBoard();
    const bool gameResultVisible = gameInterface && gameInterface->GetCombatInterface() &&
        gameInterface->GetCombatInterface()->IsShowResult();
    const bool chatVisible = gameInterface && gameInterface->GetCombatInterface() &&
        gameInterface->GetCombatInterface()->IsChatVisible();
    const bool myCharacterDead = g_pGame && g_pGame->m_pMyCharacter &&
        g_pGame->m_pMyCharacter->IsDead();
    const int respawnSeconds = g_pGame ? g_pGame->GetMatch()->GetRemainedSpawnTime() : -1;
    const bool spawnRequested = g_pGame && g_pGame->GetSpawnRequested();
    const int stageGameType = ZGetGameClient() ? static_cast<int>(ZGetGameClient()->GetMatchStageSetting()->GetGameType()) : -1;
    const int matchGameType = g_pGame ? static_cast<int>(g_pGame->GetMatch()->GetMatchType()) : -1;
    const int redTeamScore = g_pGame ? g_pGame->GetMatch()->GetTeamScore(MMT_RED) : -1;
    const int blueTeamScore = g_pGame ? g_pGame->GetMatch()->GetTeamScore(MMT_BLUE) : -1;
    const int redTeamKills = g_pGame ? g_pGame->GetMatch()->GetTeamKills(MMT_RED) : -1;
    const int blueTeamKills = g_pGame ? g_pGame->GetMatch()->GetTeamKills(MMT_BLUE) : -1;
    const int playerTeam = g_pGame && g_pGame->m_pMyCharacter ? g_pGame->m_pMyCharacter->GetTeamID() : -1;
    const MUID stageUID = ZGetGameClient() ? ZGetGameClient()->GetStageUID() : MUID(0, 0);
    const MUID playerUID = ZGetGameClient() ? ZGetGameClient()->GetPlayerUID() : MUID(0, 0);
    snprintf(status, sizeof(status),
        "{\"ready\":%s,\"initPhase\":%d,\"state\":%d,\"logicalWidth\":%d,\"logicalHeight\":%d,\"backgroundAssetsReady\":%s,\"characterSelectionReady\":%s,\"selectedCharacterLoaded\":%s,\"gameReady\":%s,\"stageGameType\":%d,\"matchGameType\":%d,\"redTeamScore\":%d,\"blueTeamScore\":%d,\"redTeamKills\":%d,\"blueTeamKills\":%d,\"playerTeam\":%d,\"stageUidHigh\":%u,\"stageUidLow\":%u,\"playerUidHigh\":%u,\"playerUidLow\":%u,\"menuVisible\":%s,\"scoreboardVisible\":%s,\"gameResultVisible\":%s,\"chatVisible\":%s,\"myCharacterDead\":%s,\"respawnSeconds\":%d,\"spawnRequested\":%s}",
        ready ? "true" : "false", static_cast<int>(g_initPhase), gameState,
        RGetScreenWidth(), RGetScreenHeight(), g_bgAssetsCached ? "true" : "false",
        characterSelectionReady ? "true" : "false", selectedCharacterLoaded ? "true" : "false", gameReady ? "true" : "false", stageGameType, matchGameType, redTeamScore, blueTeamScore, redTeamKills, blueTeamKills, playerTeam, stageUID.High, stageUID.Low, playerUID.High, playerUID.Low,
        menuVisible ? "true" : "false", scoreboardVisible ? "true" : "false", gameResultVisible ? "true" : "false",
        chatVisible ? "true" : "false", myCharacterDead ? "true" : "false", respawnSeconds,
        spawnRequested ? "true" : "false");
    return status;
}

// Test-only keyboard injection. This goes through the same Win32 and direct
// input queues used by browser key events, without exposing state transitions.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestKey(int keyCode, int pressed)
{
    if (pressed)
    {
        InjectWin32Message(WM_KEYDOWN, keyCode, 0);
        if (keyCode == VK_ESCAPE || keyCode == VK_RETURN)
            InjectWin32Message(WM_CHAR, keyCode, 0);
    }
    else
    {
        InjectWin32Message(WM_KEYUP, keyCode, 0);
    }

    if (keyCode == VK_TAB)
        g_DInput.PushKeyEvent(0x0F, pressed != 0); // DIK_TAB
    else if (keyCode == VK_RETURN)
        g_DInput.PushKeyEvent(0x1C, pressed != 0); // DIK_RETURN
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestMouseButton(int pressed)
{
    InjectWin32Message(pressed ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0, 0);
}

// Keybind tests use these narrow probes to select an authored ActionKey widget
// and assert its resulting DirectInput value. They are excluded from production
// builds along with the rest of the UI test harness.
extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestFocusActionKey(const char* name)
{
    auto* actionKey = ZFindWidgetAs<ZActionKey>(name);
    if (!actionKey)
        return 0;
    actionKey->SetFocus();
    return actionKey->IsFocus() ? 1 : 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestGetActionKey(const char* name, int alternate)
{
    auto* actionKey = ZFindWidgetAs<ZActionKey>(name);
    if (!actionKey)
        return -1;

    int key = -1;
    if (alternate)
        actionKey->GetActionAltKey(&key);
    else
        actionKey->GetActionKey(&key);
    return key;
}

// Issues the normal server-side suicide request so the respawn UI can be tested.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestRequestSuicide()
{
    if (g_pGame && g_pGame->m_pMyCharacter && !g_pGame->m_pMyCharacter->IsDead())
        ZPostRequestSuicide(ZGetGameClient()->GetPlayerUID());
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowQuestKo(int kills)
{
    if (auto* effects = ZGetScreenEffectManager())
        effects->SetKO(kills);
}

// Focused visual-audit entry point. It exercises only normal screen-effect
// creation; the following frames use the production update and draw pipeline.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowScreenEffect(int effect)
{
    auto* effects = ZGetScreenEffectManager();
    if (!effects)
        return;

    switch (effect) {
    case 0: effects->AddRoundStart(2); break;
    case 1: effects->SetCombo(5); break;
    case 2: effects->AddWin(); break;
    case 3: effects->AddLose(); break;
    case 4: effects->SetWeaponPromptForTest(1); break;
    case 5: effects->SetWeaponPromptForTest(2); break;
    case 6:
        if (auto* quest = ZGetQuest()) {
            auto& bosses = quest->GetGameInfo()->GetBosses();
            bosses.clear();
            for (ZObjectManager::iterator it = ZGetObjectManager()->begin(); it != ZGetObjectManager()->end(); ++it) {
                if ((*it).second->IsNPC()) {
                    bosses.push_back((*it).second->GetUID());
                    break;
                }
            }
        }
        break;
    default: break;
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetQuestHpAp(int hpPercent, int apPercent)
{
    for (auto& [uid, character] : *ZGetCharacterManager()) {
        const auto* property = character->GetProperty();
        character->SetHP(static_cast<int>(property->fMaxHP * hpPercent / 100.0f));
        character->SetAP(static_cast<int>(property->fMaxAP * apPercent / 100.0f));
    }
}


extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSelectQuestStageItem()
{
    if (auto* list = ZFindWidgetAs<MListBox>("Stage_SacrificeItemListbox"))
        list->SetSelIndex(0);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestCreateCharacter(const char* name)
{
    if (!name || !*name || !ZGetGameInterface() || !ZGetGameInterface()->GetCharacterSelectView())
        return;
    for (int slot = 0; slot < 4; ++slot) {
        if (ZGetGameInterface()->GetCharacterSelectView()->IsEmpty(slot)) {
            ZPostCreateMyChar(ZGetGameClient()->GetPlayerUID(), slot, const_cast<char*>(name), 0, 0, 0, 0);
            return;
        }
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestCreateStage()
{
    if (auto* client = ZGetGameClient())
        ZPostStageCreate(client->GetPlayerUID(), "QuestAudit", false, "");
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestStartStage()
{
    if (auto* client = ZGetGameClient())
    {
        ZPostStageState(client->GetPlayerUID(), client->GetStageUID(), MOSS_READY);
        ZPostStageStart(client->GetPlayerUID(), client->GetStageUID());
    }
}

// Leave the current battle and return to the stage lobby.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestLeaveBattle()
{
    auto* client = ZGetGameClient();
    if (!client) return;
    ZPostStageLeaveBattle(client->GetPlayerUID(), client->GetStageUID());
}

// Enters the battle of a stage whose game is already running (late join): the
// same request as the stage room's "ForcedEntryToGame" button.  The server
// answers with MC_MATCH_STAGE_ENTERBATTLE / the forced-entry launch.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestForcedEntry()
{
    auto* client = ZGetGameClient();
    if (!client || client->GetMatchStageSetting()->GetMapName()[0] == 0)
        return;
    ZPostRequestForcedEntry(client->GetPlayerUID(), client->GetStageUID());
}

// Changes the already-created isolated test stage through the same server
// command as the Stage Setting dialog, then waits for the server response.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetTdmStage()
{
    auto* client = ZGetGameClient();
    if (!client)
        return;

    client->GetMatchStageSetting()->SetGameType(MMATCH_GAMETYPE_DEATHMATCH_TEAM2);
    MSTAGE_SETTING_NODE setting = *client->GetMatchStageSetting()->GetStageSetting();
    setting.nGameType = MMATCH_GAMETYPE_DEATHMATCH_TEAM2;
    ZPostStageSetting(client->GetPlayerUID(), client->GetStageUID(), &setting);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetQuestStage()
{
    auto* client = ZGetGameClient();
    if (!client)
        return;

    client->GetMatchStageSetting()->SetGameType(MMATCH_GAMETYPE_QUEST);
    MSTAGE_SETTING_NODE setting = *client->GetMatchStageSetting()->GetStageSetting();
    setting.nGameType = MMATCH_GAMETYPE_QUEST;
    ZPostStageSetting(client->GetPlayerUID(), client->GetStageUID(), &setting);
}

// Change the stage's game type the way the stage lobby's game-type combo does
// (ZGetStageSettingStageTypeListener): select the combo entry for gameType
// (MMATCH_GAMETYPE), then InitStageSettingGameFromGameType + PostDataToServer.
// Returns 0 when the combo or the entry is missing.
extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestStageTypeViaCombo(int gameType)
{
    auto* pCB = ZFindWidgetAs<MComboBox>("StageType");
    if (!pCB || gameType < 0 || gameType >= MMATCH_GAMETYPE_MAX)
        return 0;
    const char* name = ZGetGameTypeManager()->GetGameTypeStr(MMATCH_GAMETYPE(gameType));
    for (int i = 0; i < pCB->GetCount(); ++i)
    {
        if (strcmp(pCB->GetString(i), name) == 0)
        {
            pCB->SetSelIndex(i);
            ZStageSetting::InitStageSettingGameFromGameType();
            ZStageSetting::PostDataToServer();
            return 1;
        }
    }
    return 0;
}

// The client's copy of the stage setting, and whether the Stage Setting
// widgets that BuildStageSetting reads HP/AP from exist.
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestStageSettingJson()
{
    static char buf[384];
    auto* client = ZGetGameClient();
    if (!client) { snprintf(buf, sizeof(buf), "{}"); return buf; }
    const MSTAGE_SETTING_NODE* s = client->GetMatchStageSetting()->GetStageSetting();
    snprintf(buf, sizeof(buf),
        "{\"gameType\":%d,\"map\":\"%s\",\"forceHPAP\":%d,\"hp\":%d,\"ap\":%d,\"vanilla\":%d,\"netcode\":%d,"
        "\"maxPlayers\":%d,\"limitTime\":%d,\"swordsOnly\":%d,\"hpWidget\":%d,\"apWidget\":%d,\"forceHPAPWidget\":%d}",
        (int)s->nGameType, s->szMapName, (int)s->ForceHPAP, s->HP, s->AP, (int)s->VanillaMode, (int)s->Netcode,
        s->nMaxPlayers, s->nLimitTime, (int)s->SwordsOnly, ZFindWidget("StageHP") ? 1 : 0, ZFindWidget("StageAP") ? 1 : 0,
        ZFindWidget("StageForceHPAP") ? 1 : 0);
    return buf;
}

// The local player in game: HP/AP, max HP, dead flag, deaths, height.
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestMyCharacterJson()
{
    static char buf[256];
    ZGame* game = ZGetGame();
    ZMyCharacter* me = game ? game->m_pMyCharacter : nullptr;
    if (!me) { snprintf(buf, sizeof(buf), "null"); return buf; }
    snprintf(buf, sizeof(buf), "{\"hp\":%d,\"ap\":%d,\"maxHP\":%d,\"dead\":%d,\"deaths\":%d,\"z\":%.0f,\"time\":%.3f}",
        (int)me->GetHP(), (int)me->GetAP(), (int)me->GetProperty()->fMaxHP, me->IsDead() ? 1 : 0,
        me->GetStatus()->nDeaths, me->GetPosition().z, game->GetTime());
    return buf;
}

// Null-draw for headless runs: the frame runs, the GPU draws are skipped
// (D3D9SetNullDraw in the D3D9 wrapper).
extern "C" void D3D9SetNullDraw(int on);
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetNullDraw(int on)
{
    D3D9SetNullDraw(on);
}

// Duel uses a separate rule and observer HUD. Keep this test-only setup
// separate from the general authenticated UI audit.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetDuelStage()
{
    auto* client = ZGetGameClient();
    if (!client)
        return;

    client->GetMatchStageSetting()->SetGameType(MMATCH_GAMETYPE_DUEL);
    MSTAGE_SETTING_NODE setting = *client->GetMatchStageSetting()->GetStageSetting();
    setting.nGameType = MMATCH_GAMETYPE_DUEL;
    ZPostStageSetting(client->GetPlayerUID(), client->GetStageUID(), &setting);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestEnableObserver()
{
    auto* combat = ZGetGameInterface()->GetCombatInterface();
    if (!combat)
        return;

    auto* observer = combat->GetObserver();
    observer->Show(true);
    observer->SetFirstTarget();
}

// Bit 0: observer visible, bit 1: Duel frame bitmap resolved,
// bit 2: active match is Duel, bit 3: observer has a target,
// bit 4: Duel champion and challenger were received,
// bit 5: the Duel round is ready to spawn them.
extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestGetDuelObserverStatus()
{
    int status = 0;
    if (auto* combat = ZGetGameInterface()->GetCombatInterface())
    {
        auto* observer = combat->GetObserver();
        if (observer->IsVisible()) status |= 1;
        if (observer->GetTargetCharacter()) status |= 8;
    }
    if (MBitmapManager::Get("duel_score.tga")) status |= 2;
    if (g_pGame && g_pGame->GetMatch()->GetMatchType() == MMATCH_GAMETYPE_DUEL)
    {
        status |= 4;
        auto* rule = static_cast<ZRuleDuel*>(g_pGame->GetMatch()->GetRule());
        if (rule && rule->QInfo.m_uidChampion != MUID(0, 0) && rule->QInfo.m_uidChallenger != MUID(0, 0))
            status |= 16;
        if (rule && rule->QInfo.m_bIsRoundEnd) status |= 32;
    }
    return status;
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestJoinStage(unsigned int high, unsigned int low)
{
    if (auto* client = ZGetGameClient())
        ZPostRequestStageJoin(client->GetPlayerUID(), MUID(high, low));
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetTeam(int team)
{
    if (auto* client = ZGetGameClient())
        ZPostStageTeam(client->GetPlayerUID(), client->GetStageUID(), static_cast<MMatchTeam>(team));
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSetReady()
{
    if (auto* client = ZGetGameClient())
        ZPostStageState(client->GetPlayerUID(), client->GetStageUID(), MOSS_READY);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestReportKilledBy(unsigned int high, unsigned int low)
{
    ZPostGameKill(MUID(high, low));
}

// Starts the regular client-side finish sequence. The MatchServer has already
// created the isolated test stage, so this exercises the real result UI
// without altering persistent account state.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestFinishGame()
{
    if (auto* gameInterface = ZGetGameInterface())
        if (auto* combatInterface = gameInterface->GetCombatInterface())
            combatInterface->Finish();
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestToggleHelp()
{
    if (g_pGame)
        g_pGame->m_HelpScreen.ChangeMode();
}

// Enters the lobby without depending on an asynchronous channel-join reply.
// This is intentionally test-only; it lets visual tests inspect lobby panels
// after authentication when the native server is unavailable or slow.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestEnterLobby()
{
    if (auto* gameInterface = ZGetGameInterface())
        gameInterface->SetState(GUNZ_LOBBY);
}

// Runs the same client action as the Select button without relying on a
// browser-coordinate click. The MatchServer response performs the channel join.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSelectCurrentCharacter()
{
    if (auto* gameInterface = ZGetGameInterface())
        gameInterface->OnCharSelect();
}

// Logs in by filling the login form and invoking the production LoginOK
// listener, avoiding the overlay text inputs and canvas hit testing. Returns 1
// once the login request was issued, 0 if the login screen is not ready; the
// login result still arrives asynchronously, so callers wait for the next state.
//
// Test builds connect straight to the WebSocket endpoint from the page URL, so
// no locator ever fills the server list or marks a server live. This hook
// therefore selects a usable entry, adding a placeholder one if the list has
// none, and forces it live so LoginOK is not refused. The placeholder address is
// never dialed in WebSocket mode.
extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestLoginWithPassword(const char* username, const char* password)
{
    auto* gameInterface = ZGetGameInterface();
    if (!gameInterface || !username || !password)
        return 0;

    auto* resource = gameInterface->GetIDLResource();
    auto* serverList = ZFindWidgetAs<ZServerView>("SelectedServer");
    auto* loginId = ZFindWidgetAs<MEdit>("LoginID");
    auto* loginPassword = ZFindWidgetAs<MEdit>("LoginPassword");
    auto* loginButton = resource ? resource->FindWidget("LoginOK") : nullptr;
    if (!loginId || !loginPassword || !loginButton || !serverList)
        return 0;

    const ServerInfo* server = nullptr;
    for (int i = 0; i < 16; ++i)
    {
        serverList->SetCurrSel(i);
        server = serverList->GetSelectedServer();
        if (server && server->nType != 0)
            break;
    }
    if (!server || server->nType == 0)
    {
        serverList->ClearServerList();
        serverList->AddServer("Test Server", "127.0.0.1", 6000, 2, 0, 1000, true);
        serverList->SetCurrSel(0);
        server = serverList->GetSelectedServer();
    }
    if (!server)
        return 0;

    const_cast<ServerInfo*>(server)->bIsLive = true;

    loginId->SetText(username);
    loginPassword->SetText(password);
    ZGetLoginListener()->OnCommand(loginButton, MBTN_CLK_MSG);
    return 1;
}

// Greeter has no authored entry point in the browser login shell, but its
// responsive layout still needs coverage. Keep these transitions narrowly
// scoped to that otherwise-unreachable screen rather than exposing a generic
// state setter to test code.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowGreeter()
{
    if (auto* gameInterface = ZGetGameInterface())
        gameInterface->SetState(GUNZ_GREETER);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestReturnToLogin()
{
    if (auto* gameInterface = ZGetGameInterface())
        gameInterface->SetState(GUNZ_LOGIN);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowResizeConfirm(int resized)
{
    if (auto* options = ZGetOptionInterface()) options->ShowResizeConfirmDialog(resized != 0);
}
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowNetworkPortConfirm()
{
    if (auto* options = ZGetOptionInterface()) options->ShowNetworkPortConfirmDialog();
}
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowGenericConfirm()
{
    if (auto* gameInterface = ZGetGameInterface()) gameInterface->ShowConfirmMessage("UI layout confirmation");
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestDismissGenericConfirm()
{
    if (auto* gameInterface = ZGetGameInterface()) gameInterface->DismissConfirmMessage();
}
// The TDM HUD is created by ZCombatInterface::OnCreate. These compatibility
// exports deliberately have no side effects; runtime tests observe that HUD.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestShowCombatTdmInfo() {}
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestHideCombatTdmInfo() {}

extern "C" EMSCRIPTEN_KEEPALIVE int WasmUiTestIsWidgetVisible(const char* name)
{
    if (!name)
        return 0;

    MWidget* widget = ZFindWidget(name);
    MWidget* gameInterface = ZGetGameInterface();
    for (; widget && widget != gameInterface; widget = widget->GetParent()) {
        if (!widget->IsVisible())
            return 0;
    }
    return widget == gameInterface;
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestOpenClanCreateDialog()
{
    if (auto* button = ZFindWidget("LobbyPlayerListTabClanCreateButton"))
        ZGetLobbyPlayerListTabClanCreateButtonListener()->OnCommand(button, MBTN_CLK_MSG);
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSelectLobbyFriendTab()
{
    if (auto* list = ZFindWidgetAs<ZPlayerListBox>("LobbyChannelPlayerList"))
        list->InitUI(ZPlayerListBox::PlayerListMode::ChannelFriend);
}

// Selects the lobby clan page through the same tab and list models used by the
// normal UI. This keeps the visual regression suite independent of hard-coded
// screen coordinates while exercising the clan creation panel's layout.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSelectLobbyClanTab()
{
    auto* list = ZFindWidgetAs<ZPlayerListBox>("LobbyChannelPlayerList");
    if (!list)
        return;

    // The lower-right Lobby/Friends/Clan selector belongs to the player list,
    // not the unrelated PlayerListControl tab widget. InitUI changes the same
    // local mode and artwork as SetMode without issuing a server request that
    // can overwrite the test state before the frame is captured.
    list->InitUI(ZPlayerListBox::PlayerListMode::ChannelClan);

    // Test accounts can carry a pre-existing clan membership. Show the same
    // authored panel explicitly so its geometry is covered regardless of
    // account data. Force the panel visible after selecting the normal list
    // mode so an asynchronous data response cannot hide it before capture.
    if (auto* frame = ZFindWidget("LobbyPlayerListClanCreateFrame"))
    {
        auto showChildren = [](MWidget* widget, auto&& showChildren) -> void
        {
            widget->Show(true);
            for (int i = 0; i < widget->GetChildCount(); ++i)
                showChildren(widget->GetChild(i), showChildren);
        };

        for (MWidget* widget = frame; widget && widget != ZGetGameInterface(); widget = widget->GetParent())
            widget->Show(true);
        showChildren(frame, showChildren);

        if (auto* createButton = ZFindWidget("LobbyPlayerListTabClanCreateButton")) {
            for (MWidget* widget = createButton; widget && widget != ZGetGameInterface(); widget = widget->GetParent())
                widget->Show(true);
            showChildren(createButton, showChildren);
        }

        if (auto* options = ZApplication::GetOptionInterface()) {
            for (int i = 0; i < frame->GetChildCount(); ++i) {
                MWidget* child = frame->GetChild(i);
                if (child->GetIDLRect().w > 0 && child->GetIDLRect().h > 0)
                    options->ResizeWidgetRecursive(child, RGetScreenWidth(), RGetScreenHeight());
            }
            if (auto* createButton = ZFindWidget("LobbyPlayerListTabClanCreateButton")) {
                if (createButton->GetIDLRect().w > 0 && createButton->GetIDLRect().h > 0)
                    options->ResizeWidgetRecursive(createButton, RGetScreenWidth(), RGetScreenHeight());
            }
        }
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestSelectLobbyChannelTab()
{
    auto* list = ZFindWidgetAs<ZPlayerListBox>("LobbyChannelPlayerList");
    if (!list)
        return;

    list->InitUI(ZPlayerListBox::PlayerListMode::Channel);
}

// ── Quest-shop / inventory / sacrifice-slot test exports (HARNESS only) ──────

// Triggers the shop item list request (async). Call, then wait ~2s for items to arrive,
// then call WasmUiTestGetShopQuestItems() to read them.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestRequestShopItems()
{
    if (ZGetGameClient() && ZGetShop())
        ZGetShop()->Create();
}

// Returns JSON array of quest items that the client resolved from the shop list.
// Format: [{"id":<int>,"name":"<str>","price":<int>}, ...]
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestGetShopQuestItems()
{
    static char buf[4096];
    buf[0] = '[';
    int pos = 1;
    bool first = true;
    ZShop* shop = ZGetShop();
    int count = shop ? shop->GetItemCount() : 0;
    for (int i = 0; i < count && pos < (int)sizeof(buf) - 80; i++) {
        u32 id = shop->GetItemID(i);
        MQuestItemDesc* desc = GetQuestItemDescMgr().FindQItemDesc(id);
        if (!desc) continue;
        char entry[256];
        int n = snprintf(entry, sizeof(entry), "%s{\"id\":%u,\"name\":\"%s\",\"price\":%d}",
            first ? "" : ",", id, desc->m_szQuestItemName, desc->m_nPrice);
        if (n > 0 && pos + n < (int)sizeof(buf) - 4) {
            memcpy(buf + pos, entry, n);
            pos += n;
            first = false;
        }
    }
    buf[pos++] = ']';
    buf[pos] = '\0';
    return buf;
}

// Sends buy request for one quest item by numeric ID.
// Server responds asynchronously: BP decreases, inventory count increases.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestBuyQuestItem(int itemId)
{
    auto* client = ZGetGameClient();
    if (client)
        ZPostRequestBuyQuestItem(client->GetPlayerUID(), (u64)(unsigned)itemId);
}

// Returns JSON with BP and quest-item inventory.
// Format: {"bp":<int>,"items":[{"id":<int>,"count":<int>}, ...]}
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestGetQuestInventory()
{
    static char buf[4096];
    int bp = ZGetMyInfo() ? ZGetMyInfo()->GetBP() : -1;
    char* p = buf;
    char* end = buf + sizeof(buf);
    p += snprintf(p, end - p, "{\"bp\":%d,\"items\":[", bp);
    bool first = true;
    if (ZGetMyInfo()) {
        ZMyQuestItemMap& qmap = ZGetMyInfo()->GetItemList()->GetQuestItemMap();
        for (auto& kv : qmap) {
            ZMyQuestItemNode* node = kv.second;
            if (!node) continue;
            if (end - p < 64) break;
            p += snprintf(p, end - p, "%s{\"id\":%u,\"count\":%d}",
                first ? "" : ",", node->GetItemID(), node->GetCount());
            first = false;
        }
    }
    snprintf(p, end - p, "]}");
    return buf;
}

// Drops one quest item (by ID) onto sacrifice slot 0 or 1.
// The server confirms via MC_MATCH_RESPONSE_DROP_SACRIFICE_ITEM_ON_SLOT.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmUiTestDropQuestItemToSlot(int slot, int itemId)
{
    auto* client = ZGetGameClient();
    if (client)
        ZPostRequestDropSacrificeItem(client->GetPlayerUID(), slot, (u64)(unsigned)itemId);
}

// Returns JSON with the item IDs currently in each sacrifice slot (0 = empty).
// Format: {"slot0":<int>,"slot1":<int>}
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestGetSacrificeSlots()
{
    static char buf[128];
    ZStageInterface* si = ZApplication::GetStageInterface();
    u32 id0 = 0, id1 = 0;
    if (si) {
        SacrificeItemSlotDesc& s0 = si->m_SacrificeItem[0];
        SacrificeItemSlotDesc& s1 = si->m_SacrificeItem[1];
        if (s0.IsExist()) id0 = s0.GetItemID();
        if (s1.IsExist()) id1 = s1.GetItemID();
    }
    snprintf(buf, sizeof(buf), "{\"slot0\":%u,\"slot1\":%u}", id0, id1);
    return buf;
}

// Returns the text of the Stage_QuestLevel label (e.g. "Quest Level : 5").
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestGetQuestLevelLabel()
{
    static char buf[128];
    buf[0] = '\0';
    auto* label = ZFindWidgetAs<MLabel>("Stage_QuestLevel");
    if (label) {
        const char* text = label->GetText();
        if (text) strncpy(buf, text, sizeof(buf) - 1);
    }
    return buf;
}

// Returns the text of the Stage_SenarioName label (e.g. "Goblin King" for special scenario 11).
// Empty string if no scenario is selected or the widget does not exist.
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmUiTestGetScenarioLabel()
{
    static char buf[128];
    buf[0] = '\0';
    auto* label = ZFindWidgetAs<MLabel>("Stage_SenarioName");
    if (label) {
        const char* text = label->GetText();
        if (text) strncpy(buf, text, sizeof(buf) - 1);
    }
    return buf;
}

#endif

// ── Google OAuth overlay control ─────────────────────────────────────────
EM_JS(void, js_show_google_login_overlay, (int bShow), {
    if (window['showGoogleLoginOverlay'])
        window['showGoogleLoginOverlay'](bShow !== 0);
});

// Notify JS that the login screen is ready; JS reads localStorage and sets initial mode
EM_JS(void, js_init_login_screen, (), {
    if (window['initLoginScreen']) window['initLoginScreen']();
});

EM_JS(void, js_remove_local_storage, (const char* key), {
    window.localStorage.removeItem('gunz_' + UTF8ToString(key));
});

// External connection state (defined in ZGameClient.cpp)
extern bool g_bConnected;

// Pending Google login tokens — set by the KEEPALIVE exports below,
// consumed by the login screen's per-frame standby loop.
static char s_szPendingGoogleIdToken[4096]    = {};
static char s_szPendingSessionToken[4096]     = {};
static constexpr int kGoogleSessionExpiryGraceSec = 300;

extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmGetPendingGoogleIdToken()   { return s_szPendingGoogleIdToken; }
extern "C" EMSCRIPTEN_KEEPALIVE const char* WasmGetPendingSessionToken()    { return s_szPendingSessionToken; }
void WasmClearPendingGoogleIdToken()  { s_szPendingGoogleIdToken[0] = '\0'; }
void WasmClearPendingSessionToken()   { s_szPendingSessionToken[0] = '\0'; }
extern "C" EMSCRIPTEN_KEEPALIVE void WasmShowLoginOKButton(int bShow);

static void WasmClearStoredGoogleSession()
{
    js_remove_local_storage("loginMethod");
    js_remove_local_storage("GoogleSessionToken");
    js_remove_local_storage("GoogleSessionExpiresAt");
    js_remove_local_storage("GoogleUserName");
    WasmClearPendingGoogleIdToken();
    WasmClearPendingSessionToken();
}

static bool WasmReadStoredGoogleSession(char* token, size_t tokenSize, time_t* expiresAt)
{
    if (!token || tokenSize == 0 || !expiresAt) return false;

    token[0] = '\0';
    char expiresAtText[64]{};

    if (!ZGetApplication()->GetSystemValue("GoogleSessionToken", token, (int)tokenSize) || token[0] == '\0')
        return false;

    if (!ZGetApplication()->GetSystemValue("GoogleSessionExpiresAt", expiresAtText, sizeof(expiresAtText)))
    {
        mlog("Stored Google session token has no expiry; clearing session state\n");
        WasmClearStoredGoogleSession();
        return false;
    }

    char* end = nullptr;
    long long parsed = strtoll(expiresAtText, &end, 10);
    if (end == expiresAtText || *end != '\0' || parsed <= 0)
    {
        mlog("Stored Google session token has invalid expiry; clearing session state\n");
        WasmClearStoredGoogleSession();
        return false;
    }

    *expiresAt = (time_t)parsed;
    return true;
}

static bool WasmIsStoredGoogleSessionValid(const char* expectedToken)
{
    char token[4096]{};
    time_t expiresAt = 0;

    if (!WasmReadStoredGoogleSession(token, sizeof(token), &expiresAt))
        return false;

    if (expectedToken && expectedToken[0] != '\0' && strcmp(token, expectedToken) != 0)
    {
        mlog("Pending Google session token does not match stored token; clearing session state\n");
        WasmClearStoredGoogleSession();
        return false;
    }

    const time_t now = time(nullptr);
    if (expiresAt <= now + kGoogleSessionExpiryGraceSec)
    {
        mlog("Stored Google session token is expired or near expiry; clearing session state\n");
        WasmClearStoredGoogleSession();
        return false;
    }

    return true;
}

extern "C" {

EMSCRIPTEN_KEEPALIVE
void WasmClearGoogleSessionState()
{
    WasmClearStoredGoogleSession();
    WasmShowLoginOKButton(0);
    js_init_login_screen();
    mlog("WasmClearGoogleSessionState: stored session and pending tokens cleared\n");
}

EMSCRIPTEN_KEEPALIVE
int WasmPrepareStoredGoogleSession()
{
    char token[sizeof(s_szPendingSessionToken)]{};
    time_t expiresAt = 0;

    if (!WasmReadStoredGoogleSession(token, sizeof(token), &expiresAt))
        return 0;

    const time_t now = time(nullptr);
    if (expiresAt <= now + kGoogleSessionExpiryGraceSec)
    {
        mlog("WasmPrepareStoredGoogleSession: stored session expired or near expiry\n");
        WasmClearStoredGoogleSession();
        return 0;
    }

    strncpy(s_szPendingSessionToken, token, sizeof(s_szPendingSessionToken) - 1);
    s_szPendingSessionToken[sizeof(s_szPendingSessionToken) - 1] = '\0';
    mlog("WasmPrepareStoredGoogleSession: valid stored session prepared\n");
    return 1;
}

int WasmValidatePendingSessionToken()
{
    if (s_szPendingSessionToken[0] == '\0')
        return 0;

    if (!WasmIsStoredGoogleSessionValid(s_szPendingSessionToken))
        return 0;

    return 1;
}

EMSCRIPTEN_KEEPALIVE
void WasmLoginWithGoogle(const char* szIdToken)
{
    if (!szIdToken || szIdToken[0] == '\0') return;
    mlog("WasmLoginWithGoogle: token received, length=%d\n", (int)strlen(szIdToken));

    strncpy(s_szPendingGoogleIdToken, szIdToken, sizeof(s_szPendingGoogleIdToken) - 1);
    s_szPendingGoogleIdToken[sizeof(s_szPendingGoogleIdToken) - 1] = '\0';

    // If already connected to the server, post the login command immediately
    if (g_bConnected)
    {
        ZPostLoginGoogle(s_szPendingGoogleIdToken);
        s_szPendingGoogleIdToken[0] = '\0';
        mlog("WasmLoginWithGoogle: ZPostLoginGoogle dispatched immediately\n");
    }
    // Otherwise the login screen standby loop will dispatch it once connected
}

EMSCRIPTEN_KEEPALIVE
void WasmLoginWithSession(const char* szSessionToken)
{
    if (!szSessionToken || szSessionToken[0] == '\0') return;
    if (!WasmIsStoredGoogleSessionValid(szSessionToken)) return;
    mlog("WasmLoginWithSession: token received, length=%d\n", (int)strlen(szSessionToken));

    strncpy(s_szPendingSessionToken, szSessionToken, sizeof(s_szPendingSessionToken) - 1);
    s_szPendingSessionToken[sizeof(s_szPendingSessionToken) - 1] = '\0';

    // If already connected to the server, post the login command immediately
    if (g_bConnected)
    {
        ZPostLoginSession(s_szPendingSessionToken);
        s_szPendingSessionToken[0] = '\0';
        mlog("WasmLoginWithSession: ZPostLoginSession dispatched immediately\n");
    }
    // Otherwise the login screen standby loop will dispatch it once connected
}

// Store a session token for later use by ZInterfaceListener when LoginOK is clicked.
// Unlike WasmLoginWithSession, this does NOT dispatch ZPostLoginSession automatically.
EMSCRIPTEN_KEEPALIVE
void WasmSetPendingSessionToken(const char* szSessionToken)
{
    if (!szSessionToken || szSessionToken[0] == '\0') return;
    if (!WasmIsStoredGoogleSessionValid(szSessionToken)) return;
    strncpy(s_szPendingSessionToken, szSessionToken, sizeof(s_szPendingSessionToken) - 1);
    s_szPendingSessionToken[sizeof(s_szPendingSessionToken) - 1] = '\0';
    mlog("WasmSetPendingSessionToken: token stored, length=%d\n", (int)strlen(szSessionToken));
}

// Show or hide the password-form C++ widgets (inputs, labels, checkbox, button).
// Called from JS when the user picks a login method.
EMSCRIPTEN_KEEPALIVE
void WasmShowPasswordForm(int bShow)
{
    ZIDLResource* pRes = ZApplication::GetGameInterface()
                             ? ZApplication::GetGameInterface()->GetIDLResource()
                             : nullptr;
    if (!pRes) return;

    // Named interactive widgets that must be shown or hidden together.
    const char* namedWidgets[] = {
        "LoginID",           // user-id input field
        "LoginPassword",     // password input field
        "LoginRememberPass", // "Remember Password" checkbox
        "LoginOK",           // connect/login button
    };
    for (auto* name : namedWidgets)
    {
        MWidget* pWidget = pRes->FindWidget(name);
        if (pWidget) pWidget->Show(bShow != 0);
    }

    // Hide/show only the form labels that belong to the id/password area.
    // Names confirmed from IDL dump: Label_ID, Label_Password, Label_Password_Remember.
    // "Label" (server list header) and "nullLabel" must remain untouched.
    static const char* kFormLabels[] = {
        "Label_ID", "Label_Password", "Label_Password_Remember"
    };
    for (auto* name : kFormLabels)
    {
        MWidget* pLabel = pRes->FindWidget(name);
        if (pLabel) pLabel->Show(bShow != 0);
    }

    mlog("WasmShowPasswordForm: %s\n", bShow ? "shown" : "hidden");
}

// Show or hide only the LoginOK (connect/login) button — used in the session
// token path where the password fields must stay hidden but the button must be
// visible so the user can actually connect.
EMSCRIPTEN_KEEPALIVE
void WasmShowLoginOKButton(int bShow)
{
    ZIDLResource* pRes = ZApplication::GetGameInterface()
                             ? ZApplication::GetGameInterface()->GetIDLResource()
                             : nullptr;
    if (!pRes) return;
    MWidget* pWidget = pRes->FindWidget("LoginOK");
    if (pWidget) pWidget->Show(bShow != 0);
    mlog("WasmShowLoginOKButton: %s\n", bShow ? "shown" : "hidden");
}

// Clear any pending Google/session tokens (called when user switches login method)
EMSCRIPTEN_KEEPALIVE
void WasmCancelGoogleLogin()
{
    s_szPendingGoogleIdToken[0] = '\0';
    s_szPendingSessionToken[0]  = '\0';
    mlog("WasmCancelGoogleLogin: pending tokens cleared\n");
}

} // extern "C" (Google auth exports)

extern "C" {

EMSCRIPTEN_KEEPALIVE
void UpdateTextInput(const char* text) {
    // Legacy support for single-input logic if still used via ccall elsewhere
    if (!text) return;
    MWidget* pFocused = MWidget::GetFocusedWidget();
    if (pFocused && strcmp(pFocused->GetClassName(), MINT_EDIT) == 0) {
        ((MEdit*)pFocused)->SetText(text);
    }
}

EMSCRIPTEN_KEEPALIVE
void UpdateTextInputForWidget(uintptr_t widgetPtr, const char* text) {
    if (!widgetPtr || !text) return;

    MWidget* pWidget = (MWidget*)widgetPtr;
    // Safety check: is it still an Edit widget?
    if (pWidget->GetClassName() && strcmp(pWidget->GetClassName(), MINT_EDIT) == 0) {
        ((MEdit*)pWidget)->SetText(text);
    }
}

// Returns the screen rect (in Mint's 800x600 coordinate space) of a named widget
// as a comma-separated string "x,y,w,h". Returns an empty string if the widget
// is not found or the game interface is not ready.
// The rect is returned regardless of widget visibility so that JS overlay
// positioning code can anchor against widgets that may be currently hidden
// (e.g. LoginPassword while the login-method picker is showing).
// Using a string return avoids requiring HEAP32 in JS (no EXPORTED_RUNTIME_METHODS
// entry needed for raw heap access).
extern "C" EMSCRIPTEN_KEEPALIVE
const char* WasmGetWidgetRect(const char* szWidgetName) {
    static char s_buf[64];
    s_buf[0] = '\0';
    if (!szWidgetName) return s_buf;
    ZGameInterface* pGI = ZApplication::GetGameInterface();
    if (!pGI) return s_buf;
    ZIDLResource* pRes = pGI->GetIDLResource();
    if (!pRes) return s_buf;
    MWidget* pWidget = pRes->FindWidget(szWidgetName);
    if (!pWidget) return s_buf;  // removed IsVisible() — position is valid even when hidden
    MRECT r = pWidget->GetScreenRect();
    snprintf(s_buf, sizeof(s_buf), "%d,%d,%d,%d", r.x, r.y, r.w, r.h);
    return s_buf;
}

int main() {
    printf("WasmMain: Entered main()!\n");
    mlog("WasmMain: Starting GunZ Client...\n");

    // Check if we are in worker mode and connect early (before asset preloading)
    if (js_CheckWorkerMode()) {
         mlog("WasmMain: Worker mode detected. Initiating connection...\n");
         js_ConnectMatchServerWorker();
    }

    // Assets are already in MEMFS (preloaded by JS via gunz_shell.html preRun)
    mlog("WasmMain: Initializing filesystem (assets preloaded by JS)...\n");

    // 1. File System
    g_App.InitFileSystem();
    
    // Cache only preloaded archives (Interface/Default for loading screen, system for config).
    // Other archives will be downloaded and cached during WASM_INIT_FETCH_ASSETS phase.
    if (g_App.GetFileSystem()) {
        mlog("WasmMain: Caching preloaded archives...\n");
        g_App.GetFileSystem()->CacheArchive("Interface/Default");
        g_App.GetFileSystem()->CacheArchive("system");
    }

    
    mlog("WasmMain: FS Initialized.\n");

    // 2. Config
    CreateRGMain();
    ZGetConfiguration()->Load();

    if (!g_App.InitLocale()) {
        mlog("WasmMain: InitLocale failed\n");
    }

    ZGetConfiguration()->ConvertMacroStrings();

    if (!InitializeNotify(g_App.GetFileSystem())) {
        mlog("WasmMain: InitializeNotify failed\n");
    }

    // 3. Setup RS2 Callbacks
    RSetFunction(RF_CREATE, OnCreate);
    RSetFunction(RF_UPDATE, OnUpdate);
    RSetFunction(RF_RENDER, OnRender);
    RSetFunction(RF_DESTROY, OnDestroy);
    RSetFunction(RF_INVALIDATE, OnInvalidate);
    RSetFunction(RF_RESTORE, OnRestore);

    // 4. Init Display — start at the browser viewport resolution, scaled by
    // devicePixelRatio / render_scale. Fall back to 800x600 if unavailable.
    {
        int nTargetW = js_GetTargetCanvasWidth();
        int nTargetH = js_GetTargetCanvasHeight();
        if (nTargetW >= 640 && nTargetH >= 480 && nTargetW <= 4096 && nTargetH <= 4096) {
            g_ModeParams.nWidth = nTargetW;
            g_ModeParams.nHeight = nTargetH;
        }
        mlog("WasmMain: Initial internal resolution %dx%d\n",
            g_ModeParams.nWidth, g_ModeParams.nHeight);
    }
    if (!RInitDisplay(nullptr, nullptr, &g_ModeParams, GraphicsAPI::D3D9)) {
        mlog("WasmMain: RInitDisplay failed\n");
        return 0;
    }

    // 5. Register Input Callbacks
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, true, key_callback);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, true, key_callback);
    emscripten_set_mousedown_callback("#canvas", nullptr, true, mouse_callback);
    emscripten_set_mouseup_callback("#canvas", nullptr, true, mouse_callback);
    emscripten_set_mousemove_callback("#canvas", nullptr, true, mouse_callback);
    emscripten_set_dblclick_callback("#canvas", nullptr, true, mouse_callback);
    emscripten_set_wheel_callback("#canvas", nullptr, true, wheel_callback);
    emscripten_set_pointerlockchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, true, pointerlockchange_callback);
    emscripten_set_pointerlockerror_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, true, pointerlockerror_callback);
    mlog("WasmMain: Input callbacks registered.\n");

    // 6. Start Main Loop (initialization continues inside via state machine,
    //    allowing the browser to paint the loading screen between phases)
    emscripten_set_main_loop(WasmMainLoop, 0, 1);

    return 1;
}

}// DIK Scan Codes from dinput.h
#define DIK_ESCAPE          0x01
#define DIK_1               0x02
#define DIK_2               0x03
#define DIK_3               0x04
#define DIK_4               0x05
#define DIK_5               0x06
#define DIK_6               0x07
#define DIK_7               0x08
#define DIK_8               0x09
#define DIK_9               0x0A
#define DIK_0               0x0B
#define DIK_W               0x11
#define DIK_A               0x1E
#define DIK_S               0x1F
#define DIK_D               0x20
#define DIK_SPACE           0x39
#define DIK_LSHIFT          0x2A
#define DIK_LCONTROL        0x1D
#define DIK_TAB             0x0F
#define DIK_Q               0x10
#define DIK_E               0x12
#define DIK_R               0x13
#define DIK_RETURN          0x1C
// Alphabet keys (additional)
#define DIK_T               0x14
#define DIK_Y               0x15
#define DIK_U               0x16
#define DIK_I               0x17
#define DIK_O               0x18
#define DIK_P               0x19
#define DIK_F               0x21
#define DIK_G               0x22
#define DIK_H               0x23
#define DIK_J               0x24
#define DIK_K               0x25
#define DIK_L               0x26
#define DIK_Z               0x2C
#define DIK_X               0x2D
#define DIK_C               0x2E
#define DIK_V               0x2F
#define DIK_B               0x30
#define DIK_N               0x31
#define DIK_M               0x32
// Symbol keys
#define DIK_MINUS           0x0C
#define DIK_EQUALS          0x0D
#define DIK_BACK            0x0E
#define DIK_LBRACKET        0x1A
#define DIK_RBRACKET        0x1B
#define DIK_SEMICOLON       0x27
#define DIK_APOSTROPHE      0x28
#define DIK_GRAVE           0x29
#define DIK_BACKSLASH       0x2B
#define DIK_COMMA           0x33
#define DIK_PERIOD          0x34
#define DIK_SLASH           0x35
// Modifier keys (additional)
#define DIK_RSHIFT          0x36
#define DIK_LMENU           0x38
#define DIK_CAPITAL         0x3A
#define DIK_RMENU           0xB8
#define DIK_RCONTROL        0x9D
// Function and special keys
#define DIK_F9              0x43
#define DIK_F10             0x44
#define DIK_SCROLL          0x46
#define DIK_F11             0x57
#define DIK_F12             0x58
#define DIK_KANA            0x70
#define DIK_CONVERT         0x79
#define DIK_NOCONVERT       0x7B
#define DIK_YEN             0x7D
#define DIK_NUMPADENTER     0x9C
#define DIK_SYSRQ           0xB7
#define DIK_PAUSE           0xC5
#define DIK_OEM_102         0x56
// Navigation keys
#define DIK_UP              0xC8
#define DIK_DOWN            0xD0
#define DIK_LEFT            0xCB
#define DIK_RIGHT           0xCD
#define DIK_HOME            0xC7
#define DIK_END             0xCF
#define DIK_PRIOR           0xC9
#define DIK_NEXT            0xD1
#define DIK_INSERT          0xD2
#define DIK_DELETE          0xD3
// Numpad keys
#define DIK_NUMLOCK         0x45
#define DIK_MULTIPLY        0x37
#define DIK_NUMPAD7         0x47
#define DIK_NUMPAD8         0x48
#define DIK_NUMPAD9         0x49
#define DIK_SUBTRACT        0x4A
#define DIK_NUMPAD4         0x4B
#define DIK_NUMPAD5         0x4C
#define DIK_NUMPAD6         0x4D
#define DIK_ADD             0x4E
#define DIK_NUMPAD1         0x4F
#define DIK_NUMPAD2         0x50
#define DIK_NUMPAD3         0x51
#define DIK_NUMPAD0         0x52
#define DIK_DECIMAL         0x53
#define DIK_DIVIDE          0xB5

BYTE MapEmscriptenCodeToDIK(const char* code) {
    if (!code) return 0;
    // mlog("MapEmscriptenCodeToDIK: code=%s\n", code);
    if (strcmp(code, "KeyW") == 0) return DIK_W;
    if (strcmp(code, "KeyA") == 0) return DIK_A;
    if (strcmp(code, "KeyS") == 0) return DIK_S;
    if (strcmp(code, "KeyD") == 0) return DIK_D;
    if (strcmp(code, "Space") == 0) return DIK_SPACE;
    if (strcmp(code, "ShiftLeft") == 0) return DIK_LSHIFT;
    if (strcmp(code, "ControlLeft") == 0) return DIK_LCONTROL;
    if (strcmp(code, "Digit1") == 0) return DIK_1;
    if (strcmp(code, "Digit2") == 0) return DIK_2;
    if (strcmp(code, "Digit3") == 0) return DIK_3;
    if (strcmp(code, "Digit4") == 0) return DIK_4;
    if (strcmp(code, "Digit5") == 0) return DIK_5;
    if (strcmp(code, "Digit6") == 0) return DIK_6;
    if (strcmp(code, "Digit7") == 0) return DIK_7;
    if (strcmp(code, "Digit8") == 0) return DIK_8;
    if (strcmp(code, "Digit9") == 0) return DIK_9;
    if (strcmp(code, "Digit0") == 0) return DIK_0;
    if (strcmp(code, "Escape") == 0) return DIK_ESCAPE;
    if (strcmp(code, "Tab") == 0) return DIK_TAB;
    // F1-F8 are reserved for the client's macro system and are deliberately
    // excluded from action-key bindings by ZActionKey::m_ForbidKey.
    if (strcmp(code, "F9") == 0) return DIK_F9;
    if (strcmp(code, "F10") == 0) return DIK_F10;
    if (strcmp(code, "F11") == 0) return DIK_F11;
    if (strcmp(code, "F12") == 0) return DIK_F12;
    if (strcmp(code, "ScrollLock") == 0) return DIK_SCROLL;
    if (strcmp(code, "PrintScreen") == 0) return DIK_SYSRQ;
    if (strcmp(code, "Pause") == 0) return DIK_PAUSE;
    if (strcmp(code, "KeyQ") == 0) return DIK_Q;
    if (strcmp(code, "KeyE") == 0) return DIK_E;
    if (strcmp(code, "KeyR") == 0) return DIK_R;
    if (strcmp(code, "Enter") == 0) return DIK_RETURN;
    // Alphabet keys (additional)
    if (strcmp(code, "KeyB") == 0) return DIK_B;
    if (strcmp(code, "KeyC") == 0) return DIK_C;
    if (strcmp(code, "KeyF") == 0) return DIK_F;
    if (strcmp(code, "KeyG") == 0) return DIK_G;
    if (strcmp(code, "KeyH") == 0) return DIK_H;
    if (strcmp(code, "KeyI") == 0) return DIK_I;
    if (strcmp(code, "KeyJ") == 0) return DIK_J;
    if (strcmp(code, "KeyK") == 0) return DIK_K;
    if (strcmp(code, "KeyL") == 0) return DIK_L;
    if (strcmp(code, "KeyM") == 0) return DIK_M;
    if (strcmp(code, "KeyN") == 0) return DIK_N;
    if (strcmp(code, "KeyO") == 0) return DIK_O;
    if (strcmp(code, "KeyP") == 0) return DIK_P;
    if (strcmp(code, "KeyT") == 0) return DIK_T;
    if (strcmp(code, "KeyU") == 0) return DIK_U;
    if (strcmp(code, "KeyV") == 0) return DIK_V;
    if (strcmp(code, "KeyX") == 0) return DIK_X;
    if (strcmp(code, "KeyY") == 0) return DIK_Y;
    if (strcmp(code, "KeyZ") == 0) return DIK_Z;
    // Symbol keys
    if (strcmp(code, "Minus") == 0) return DIK_MINUS;
    if (strcmp(code, "Equal") == 0) return DIK_EQUALS;
    if (strcmp(code, "Backspace") == 0) return DIK_BACK;
    if (strcmp(code, "BracketLeft") == 0) return DIK_LBRACKET;
    if (strcmp(code, "BracketRight") == 0) return DIK_RBRACKET;
    if (strcmp(code, "Semicolon") == 0) return DIK_SEMICOLON;
    if (strcmp(code, "Quote") == 0) return DIK_APOSTROPHE;
    if (strcmp(code, "Backquote") == 0) return DIK_GRAVE;
    if (strcmp(code, "Backslash") == 0) return DIK_BACKSLASH;
    if (strcmp(code, "IntlBackslash") == 0) return DIK_OEM_102;
    if (strcmp(code, "IntlYen") == 0) return DIK_YEN;
    if (strcmp(code, "Comma") == 0) return DIK_COMMA;
    if (strcmp(code, "Period") == 0) return DIK_PERIOD;
    if (strcmp(code, "Slash") == 0) return DIK_SLASH;
    // Navigation keys
    if (strcmp(code, "ArrowUp") == 0) return DIK_UP;
    if (strcmp(code, "ArrowDown") == 0) return DIK_DOWN;
    if (strcmp(code, "ArrowLeft") == 0) return DIK_LEFT;
    if (strcmp(code, "ArrowRight") == 0) return DIK_RIGHT;
    if (strcmp(code, "Home") == 0) return DIK_HOME;
    if (strcmp(code, "End") == 0) return DIK_END;
    if (strcmp(code, "PageUp") == 0) return DIK_PRIOR;
    if (strcmp(code, "PageDown") == 0) return DIK_NEXT;
    if (strcmp(code, "Insert") == 0) return DIK_INSERT;
    if (strcmp(code, "Delete") == 0) return DIK_DELETE;
    // Modifier keys (additional)
    if (strcmp(code, "ShiftRight") == 0) return DIK_RSHIFT;
    if (strcmp(code, "AltLeft") == 0) return DIK_LMENU;
    if (strcmp(code, "AltRight") == 0) return DIK_RMENU;
    if (strcmp(code, "AltGraph") == 0) return DIK_RMENU;
    if (strcmp(code, "ControlRight") == 0) return DIK_RCONTROL;
    if (strcmp(code, "CapsLock") == 0) return DIK_CAPITAL;
    if (strcmp(code, "KanaMode") == 0) return DIK_KANA;
    if (strcmp(code, "Convert") == 0) return DIK_CONVERT;
    if (strcmp(code, "NonConvert") == 0) return DIK_NOCONVERT;
    // Numpad keys
    if (strcmp(code, "Numpad0") == 0) return DIK_NUMPAD0;
    if (strcmp(code, "Numpad1") == 0) return DIK_NUMPAD1;
    if (strcmp(code, "Numpad2") == 0) return DIK_NUMPAD2;
    if (strcmp(code, "Numpad3") == 0) return DIK_NUMPAD3;
    if (strcmp(code, "Numpad4") == 0) return DIK_NUMPAD4;
    if (strcmp(code, "Numpad5") == 0) return DIK_NUMPAD5;
    if (strcmp(code, "Numpad6") == 0) return DIK_NUMPAD6;
    if (strcmp(code, "Numpad7") == 0) return DIK_NUMPAD7;
    if (strcmp(code, "Numpad8") == 0) return DIK_NUMPAD8;
    if (strcmp(code, "Numpad9") == 0) return DIK_NUMPAD9;
    if (strcmp(code, "NumpadDecimal") == 0) return DIK_DECIMAL;
    if (strcmp(code, "NumpadEnter") == 0) return DIK_NUMPADENTER;
    if (strcmp(code, "NumpadAdd") == 0) return DIK_ADD;
    if (strcmp(code, "NumpadSubtract") == 0) return DIK_SUBTRACT;
    if (strcmp(code, "NumpadMultiply") == 0) return DIK_MULTIPLY;
    if (strcmp(code, "NumpadDivide") == 0) return DIK_DIVIDE;
    if (strcmp(code, "NumLock") == 0) return DIK_NUMLOCK;
    return 0;
}

// Offline host settings. Reuse the same action map and sound controls as the native options.
EM_JS(void, LocalBinding, (const char* action, char* dest), {
    var code = window['gunzPrefs']['keys'][UTF8ToString(action)] || "";
    stringToUTF8(code, dest, 32);
});

// The offline armory selects one of the character's existing slots. Never
// create a new item or refill its ammunition when reopening the menu.
extern "C" EMSCRIPTEN_KEEPALIVE int WasmLocalMachineGun(int equip) {
    auto* player = g_pGame ? g_pGame->m_pMyCharacter : nullptr;
    auto* ui = ZApplication::GetGameInterface();
    if (!localPractice || !ui || !player || player->IsDead()) return 0;
    auto* items = player->GetItems();
    for (auto slot : {MMCIP_PRIMARY, MMCIP_SECONDARY}) {
        auto* item = items->GetItem(slot);
        if (!item || item->IsEmpty()) continue;
        const auto* desc = item->GetDesc();
        if (!desc || desc->m_nWeaponType != MWT_MACHINEGUN) continue;
        if (equip && items->GetSelectedWeaponParts() != slot)
            ui->ChangeWeapon(slot == MMCIP_PRIMARY ? ZCWT_PRIMARY : ZCWT_SECONDARY);
        const bool active = items->GetSelectedWeaponParts() == slot;
        EM_ASM({
            if (window['gzMachineGun'])
                window['gzMachineGun'](UTF8ToString($0), $1, $2, $3, $4, $5, $6, $7);
        }, desc->m_szName, desc->m_nDamage, desc->m_nDelay, desc->m_nMagazine,
           item->GetBulletAMagazine(), item->GetBullet(), int(active), int(slot == MMCIP_PRIMARY));
        return active ? 2 : 1;
    }
    return 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE void WasmMapQuality(int level, int shadeWhite) {
    if (level < 0 || level > LocalMap::WhiteShaded) level = LocalMap::Original;
    LocalMap::selected = level == LocalMap::WhiteShaded && !shadeWhite
        ? LocalMap::WhiteFlat : static_cast<LocalMap::Quality>(level);
}

// Use the original 4:3 reference angle. GetFOV adapts it to the viewport.
extern "C" EMSCRIPTEN_KEEPALIVE void WasmLocalView(int firstPerson, int fov, int gunX, int gunY, int hideHands) {
    LocalHands::showHands = !hideHands;
    // Slider units are percentages of the viewport, converted to clip space.
    LocalHands::offsetX = std::clamp(gunX, -20, 20) * 0.02f;
    LocalHands::offsetY = std::clamp(gunY, -15, 15) * 0.02f;
    auto* ui = ZApplication::GetGameInterface();
    if (!ui || !g_pGame) return;
    ui->GetCamera()->SetFirstPerson(firstPerson != 0);
    if (fov < 60) fov = 60;
    if (fov > 110) fov = 110;
    SetFOV(float(fov) * (PI_FLOAT / 180.f));
}

extern "C" EMSCRIPTEN_KEEPALIVE int WasmLocalOptions(int sensitivity, int invert, int music, int effects, int rebind) {
    if (!g_bClientReady || !g_pInput) return 0;
    Z_MOUSE_SENSITIVITY = sensitivity / 200.f;
    Z_MOUSE_INVERT = invert != 0;
    Z_AUDIO_BGM_VOLUME = music / 100.f;
    Z_AUDIO_EFFECT_VOLUME = effects / 100.f;
    if (auto* engine = ZApplication::GetSoundEngine()) {
        engine->SetMusicVolume(Z_AUDIO_BGM_VOLUME);
        engine->SetEffectVolume(Z_AUDIO_EFFECT_VOLUME);
    }
    if (!rebind) return 1;
    g_pInput->ClearActionKey();
    int applied = 0;
    auto* actions = ZGetConfiguration()->GetKeyboard()->ActionKeys;
    for (int i = 0; i < ZACTION_COUNT; ++i) {
        g_pInput->OnActionKey(i, false);
        char code[32] = {};
        LocalBinding(actions[i].szName, code);
        int key = MapEmscriptenCodeToDIK(code);
        if (!strncmp(code, "Mouse", 5) && code[5] >= '0' && code[5] <= '4') {
            const int buttons[] = {258, 260, 259, 261, 262};
            key = buttons[code[5] - '0'];
        }
        if (key) {
            actions[i].nVirtualKey = key;
            if (i == ZACTION_USE_WEAPON) actions[i].nVirtualKeyAlt = -1;
            g_pInput->RegisterActionKey(i, key);
            ++applied;
        }
    }
    // Explicit bindings have priority over chat and the legacy alternate shortcuts.
    for (int i = 0; i < ZACTION_COUNT; ++i) {
        if (actions[i].nVirtualKey >= 0) g_pInput->RegisterActionKey(i, actions[i].nVirtualKey);
        if (actions[i].nVirtualKeyAlt >= 0) g_pInput->RegisterActionKey(i, actions[i].nVirtualKeyAlt);
    }
    g_pInput->RegisterActionKey(ZACTION_USE_WEAPON, DIK_LCONTROL);
    return applied;
}

// Define Input Callbacks
EM_BOOL key_callback(int eventType, const EmscriptenKeyboardEvent *e, void *userData) {
    // Always log keys while pointer lock is active for in-game debugging.
    bool _dbgLocked = EM_ASM_INT({ return !!document.pointerLockElement ? 1 : 0; });
    static int keyLogCount = 0;
    if (_dbgLocked || keyLogCount < 10) {
        bool _dbgInputActive = EM_ASM_INT({ return window.textInputActive ? 1 : 0; });
        mlog("WasmMain: key_callback [locked=%d] eventType=%d code=%s keyCode=%lu textInputActive=%d\n",
             (int)_dbgLocked, eventType, e->code, e->keyCode, (int)_dbgInputActive);
        if (!_dbgLocked) keyLogCount++;
    }

    bool inputActive = EM_ASM_INT({
        return window.textInputActive ? 1 : 0;
    });

    if (inputActive) {
        // HTML overlay is focused (MEdit-based login/password fields).
        // Text input is handled by JS overlay via UpdateTextInputForWidget.
        // Only forward Enter and Escape to the engine.
        if (e->keyCode == 13 || e->keyCode == 27) {
            if (eventType == EMSCRIPTEN_EVENT_KEYDOWN) {
                InjectWin32Message(WM_KEYDOWN, e->keyCode, 0);
                InjectWin32Message(WM_CHAR, e->keyCode, 0);
            } else if (eventType == EMSCRIPTEN_EVENT_KEYUP) {
                InjectWin32Message(WM_KEYUP, e->keyCode, 0);
            }
            return EM_TRUE;
        }
        return EM_FALSE;
    }

    if (eventType == EMSCRIPTEN_EVENT_KEYDOWN) {
        InjectWin32Message(WM_KEYDOWN, e->keyCode, 0);

        // Emulate Win32 TranslateMessage(): generate WM_CHAR from keydown.
        // e->key contains the printable character (respecting Shift/CapsLock),
        // or a named string like "Enter", "Escape", "Backspace" for control keys.
        if (e->key[0] != '\0' && e->key[1] == '\0') {
            // Single ASCII character (e.g. 'a', 'A', '1', '!')
            InjectWin32Message(WM_CHAR, (unsigned char)e->key[0], 0);
        } else if (strcmp(e->key, "Enter") == 0) {
            InjectWin32Message(WM_CHAR, VK_RETURN, 0);
        } else if (strcmp(e->key, "Escape") == 0) {
            InjectWin32Message(WM_CHAR, VK_ESCAPE, 0);
        } else if (strcmp(e->key, "Backspace") == 0) {
            InjectWin32Message(WM_CHAR, VK_BACK, 0);
        }

        BYTE dik = MapEmscriptenCodeToDIK(e->code);
        if (dik) {
            g_DInput.PushKeyEvent(dik, true);
        }
    } else if (eventType == EMSCRIPTEN_EVENT_KEYUP) {
        InjectWin32Message(WM_KEYUP, e->keyCode, 0);
        BYTE dik = MapEmscriptenCodeToDIK(e->code);
        if (dik) {
            g_DInput.PushKeyEvent(dik, false);
        }
    }
    return EM_TRUE;
}

EM_BOOL mouse_callback(int eventType, const EmscriptenMouseEvent *e, void *userData) {
    int logicalX, logicalY;
    ScaleMouseCoordinates(e->targetX, e->targetY, logicalX, logicalY);
    LPARAM lParam = (logicalY << 16) | (logicalX & 0xFFFF);
    WPARAM wParam = 0; // Modifiers could be added here if needed (e.g. MK_LBUTTON)

    // mlog("mouse_callback: eventType=%d, button=%d, targetX=%ld, targetY=%ld\n", eventType, e->button, e->targetX, e->targetY);

    if (eventType == EMSCRIPTEN_EVENT_MOUSEDOWN) {
        // Request pointer lock on click to entrap mouse and hide cursor
        // BUT ONLY IF THE GAME WANTS THE CURSOR HIDDEN (3D gameplay)
        // AND WE ARE ACTUALLY IN THE GAME STATE.
        ZGameInterface* pGI = ZGetGameInterface();
        bool cursorEnabled = (pGI ? pGI->IsCursorEnable() : true);
        GunzState state = (pGI ? pGI->GetState() : GUNZ_NA);
        bool isGame = (state == GUNZ_GAME);

        if (!cursorEnabled && isGame) {
            // Always leave text input mode for in-game clicks to avoid blocked keys
            // when pointer lock acquisition fails.
            // Safari can fail here because emscripten_request_pointerlock is asynchronous,
            // so call requestPointerLock() directly from JS only at this validated point.
            EM_ASM({
                window.textInputActive = false;
                var canvas = document.getElementById('canvas');
                if (canvas && !document.pointerLockElement) {
                    canvas.requestPointerLock();
                }
                if (canvas) canvas.focus();
                window._plRequestTime = Date.now();
            });
            EMSCRIPTEN_RESULT res = emscripten_request_pointerlock("#canvas", false);
            if (res != EMSCRIPTEN_RESULT_SUCCESS) {
                mlog("WasmMain: emscripten_request_pointerlock failed with result: %d\n", res);
            }
        } else {
            // Critical check: if we are NOT in game but we are currently locked, we MUST exit.
            // This can happen if state changed quickly.
            if (EM_ASM_INT({ return !!document.pointerLockElement ? 1 : 0; })) {
                emscripten_exit_pointerlock();
            }
        }

        UINT msg = 0;
        BYTE nButton = 0;
        if (e->button == 0) { msg = WM_LBUTTONDOWN; nButton = 2; }
        else if (e->button == 1) { msg = WM_MBUTTONDOWN; nButton = 4; }
        else if (e->button == 2) { msg = WM_RBUTTONDOWN; nButton = 3; }
        else if (e->button == 3) { nButton = 5; }  // M4 (back side button)
        else if (e->button == 4) { nButton = 6; }  // M5 (forward side button)

        if(msg) {
            InjectWin32Message(msg, wParam, lParam);
        }
        if(nButton) {
            g_DInput.PushMouseButtonEvent(nButton, true);
        }
        
    } else if (eventType == EMSCRIPTEN_EVENT_MOUSEUP) {
        UINT msg = 0;
        BYTE nButton = 0;
        if (e->button == 0) { msg = WM_LBUTTONUP; nButton = 2; }
        else if (e->button == 1) { msg = WM_MBUTTONUP; nButton = 4; }
        else if (e->button == 2) { msg = WM_RBUTTONUP; nButton = 3; }
        else if (e->button == 3) { nButton = 5; }  // M4 (back side button)
        else if (e->button == 4) { nButton = 6; }  // M5 (forward side button)

        if(msg) {
            InjectWin32Message(msg, wParam, lParam);
        }
        if(nButton) {
            g_DInput.PushMouseButtonEvent(nButton, false);
        }

    } else if (eventType == EMSCRIPTEN_EVENT_DBLCLICK) {
        UINT msg = 0;
        if (e->button == 0) msg = WM_LBUTTONDBLCLK;
        else if (e->button == 1) msg = WM_MBUTTONDBLCLK;
        else if (e->button == 2) msg = WM_RBUTTONDBLCLK;
        if (msg) InjectWin32Message(msg, wParam, lParam);

    } else if (eventType == EMSCRIPTEN_EVENT_MOUSEMOVE) {
        InjectWin32Message(WM_MOUSEMOVE, wParam, lParam);
        g_DInput.AccumulateMouse(e->movementX, e->movementY);
    }
    return EM_TRUE;
}

EM_BOOL wheel_callback(int eventType, const EmscriptenWheelEvent *e, void *userData) {
    // Wheel delta is usually 120 per click in Win32
    // Emscripten deltaY is pixels or lines.
    // Try scaling: -e->deltaY (up is positive in Win32, negative in JS deltaY?)
    // Actually Win32: UP is positive 120. JS: UP is negative deltaY.
    // So negate it.
    short zDelta = (short)(-e->deltaY * 40); // Arbitrary scale factor
    WPARAM wParam = (zDelta << 16);
    // Mouse Pos needed? Mint might track it, or we pass current pos
    // But ProcessEvent for Wheel might need valid X/Y in lParam too
    // Let's create dummy logic coords or cache logic coords?
    // For now safe to pass 0 or recalculate?
    // Recalculate is safer.
    // But e->mouse... contains mouse pos too in WheelEvent? Yes.
    int logicalX, logicalY;
    // EmscriptenWheelEvent inherits from MouseEvent structure layout effectively? 
    // Emscripten API: WheelEvent struct has mouse.targetX/Y
    ScaleMouseCoordinates(e->mouse.targetX, e->mouse.targetY, logicalX, logicalY);
    LPARAM lParam = (logicalY << 16) | (logicalX & 0xFFFF);
    
    InjectWin32Message(WM_MOUSEWHEEL, wParam, lParam);

    if (zDelta > 0) {
        g_DInput.PushMouseButtonEvent(0, true);
        g_DInput.PushMouseButtonEvent(0, false);
    } else if (zDelta < 0) {
        g_DInput.PushMouseButtonEvent(1, true);
        g_DInput.PushMouseButtonEvent(1, false);
    }

    return EM_TRUE;
}

EM_BOOL pointerlockchange_callback(int eventType, const EmscriptenPointerlockChangeEvent *e, void *userData) {
    // if (e->isActive) {
    //     mlog("WasmMain: Pointer Lock ACTIVATED\n");
    // } else {
    //     mlog("WasmMain: Pointer Lock DEACTIVATED\n");
    // }
    if (e->isActive) {
        EM_ASM({
            // Force-reset textInputActive when pointer lock is acquired to handle Safari
            // cases where blur does not fire.
            window.textInputActive = false;
            // Explicitly focus the canvas after blurring the current active element.
            var canvas = document.getElementById('canvas');
            if (canvas) {
                if (document.activeElement && document.activeElement !== canvas) {
                    document.activeElement.blur();
                }
                canvas.focus({ preventScroll: true });
            }
        });
    }
    return EM_TRUE;
}

EM_BOOL pointerlockerror_callback(int eventType, const void *reserved, void *userData) {
    mlog("WasmMain: Pointer Lock ERROR occurred!\n");
    return EM_TRUE;
}
