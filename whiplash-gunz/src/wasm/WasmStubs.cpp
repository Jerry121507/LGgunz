// WASM Stubs for Gunz Client
// This file provides stub implementations for Windows-specific or game-specific
// modules that are not needed for the WASM map viewer proof-of-concept.

#include <cstdio>
#include <cstdarg>
#include <list>
#include <map>
#include <string>
using std::list;
using std::map;
using std::string;
#include "MUtil.h"
#include "d3d9.h"
#include "RealSpace2.h"
using namespace RealSpace2;
#include "RBspObject.h"
#include "RLenzFlare.h"
#include "ZDirectInput.h"
#include "ZSoundEngine.h"
#include "MThread.h"
#include "MHttpSpooler.h"
#include "MTCPSocket.h"
#include "MSocket.h"
#include "MSync.h"
#include "MPacketCrypter.h"
#include "MAsyncHttp.h"
#include "upnp.h"
#include <netinet/in.h>

// D3DDeleter implementation for D3DPtr
void D3DDeleter::operator()(struct IUnknown* ptr) const {
    if (ptr) ptr->Release();
}

// SafeString.h stub
void DefaultSafeStringOnOverflow() {
    emscripten_log(EM_LOG_CONSOLE | EM_LOG_JS_STACK, "[SafeString] Overflow occurred! Check stack trace above.");
}
void(*SafeStringOnOverflowFunc)() = DefaultSafeStringOnOverflow;

// MDebug.h stubs - Logging functions
// In _PUBLISH builds, mlog is a no-op macro; no function body needed.
#ifndef _PUBLISH
#undef mlog  // remove the macro so we can define the function
void mlog(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char temp[4096];
    int n = vsnprintf(temp, sizeof(temp), format, args);
    if (n >= (int)sizeof(temp)) {
        emscripten_log(EM_LOG_CONSOLE, "mlog: Output truncated (original size: %d)", n);
    }
    emscripten_log(EM_LOG_CONSOLE | EM_LOG_NO_PATHS, "%s", temp);
    va_end(args);
}
#endif

// _ASSERT stub - in the original code, this likely triggers a debug break
// For WASM, we just log and continue (or could abort for critical errors)
#ifdef __EMSCRIPTEN__
#ifndef _ASSERT
#define _ASSERT(expression) \
    do { \
        if (!(expression)) { \
            printf("[ASSERT FAILED] %s:%d - %s\n", __FILE__, __LINE__, #expression); \
        } \
    } while (0)
#endif
#endif

// Time function stub
#include <emscripten.h>
#include <cstdint>

using u64 = uint64_t;

// GetGlobalTimeMS stub removed - using cml implementation


// RFrame function stubs - these are called during RealSpace2 initialization
// but are not needed for basic initialization testing

// MProfiler stubs
#include "SafeString.h"
#include "MProfiler.h"

MProfileStack::~MProfileStack() {}
int MProfileLoop::GetTotalTime() { return 0; }
void MProfileLoop::AddProfile(MPROFILELOG* pPL) {}

MProfiler::MProfiler() {
	m_szFirstProfileName = NULL;
	m_bEnableOneLoopProfile = false;
	m_pOneLoopProfile = NULL;
	m_pOneLoopProfileResult = NULL;
}
MProfiler::~MProfiler() {}
void MProfiler::BeginProfile(char* szProfileName) {}
void MProfiler::EndProfile(char* szProfileName) {}
bool MProfiler::FinalAnalysis(char* szFileName) { return true; }
int MProfiler::GetTotalTime(void) { return 0; }
void MProfiler::EnableOneLoopProfile(bool bEnable) {}
bool MProfiler::IsOneLoopProfile(void) { return false; }
MProfileLoop* MProfiler::GetOneLoopProfile() { return NULL; }
MProfileLoop* MProfiler::GetProfile() { return NULL; }

MProfiler g_DefaultProfiler;

// External profiling stubs
void MInitProfile() {}
void MBeginProfile(int nIndex, const char *szName) {}
void MEndProfile(int nIndex) {}
void MSaveProfile(const char *filename) {}

// Input stubs (Moved to MVK.cpp)

// ZDirectInput stubs
ZDirectInput::ZDirectInput() : m_bInitialized(FALSE), m_pDI(NULL), m_pKeyboard(NULL), m_pMouse(NULL), m_pJoystick(NULL) {}
ZDirectInput::~ZDirectInput() {}
bool ZDirectInput::CreateDirectInput() { return true; }
bool ZDirectInput::Create(HWND hWnd, BOOL bExclusive, BOOL bImmediateMode) { m_bInitialized = TRUE; return true; }
void ZDirectInput::Destroy(void) { m_bInitialized = FALSE; }
void ZDirectInput::OnActivate(bool bActive) {}
DWORD ZDirectInput::GetKeyboardBufferedData(ZDIBUFFER* pBuffer, unsigned int nBuffer) { 
    unsigned int nCount = 0;
    while (!m_KeyboardBuffer.empty() && nCount < nBuffer) {
        pBuffer[nCount++] = m_KeyboardBuffer.front();
        m_KeyboardBuffer.pop_front();
    }
    // if (nCount > 0) mlog("GetKeyboardBufferedData: returning %d events\n", nCount);
    return nCount; 
}
const char* ZDirectInput::GetKeyName(u32 nKey) {
    switch (nKey) {
    case 0x56: return "Intl Backslash";  // DIK_OEM_102
    case 0x70: return "Kana";          // DIK_KANA
    case 0x79: return "Convert";       // DIK_CONVERT
    case 0x7B: return "NonConvert";    // DIK_NOCONVERT
    case 0x7D: return "Yen";           // DIK_YEN
    case 0xB7: return "Print Screen";  // DIK_SYSRQ
    case 0xC5: return "Pause";         // DIK_PAUSE
    default: break;
    }

    // DirectInput scan code (DIK_*) to human-readable key name table
    static const char* keyNames[256] = {
        nullptr,      // 0x00
        "Escape",     // 0x01 DIK_ESCAPE
        "1",          // 0x02 DIK_1
        "2",          // 0x03 DIK_2
        "3",          // 0x04 DIK_3
        "4",          // 0x05 DIK_4
        "5",          // 0x06 DIK_5
        "6",          // 0x07 DIK_6
        "7",          // 0x08 DIK_7
        "8",          // 0x09 DIK_8
        "9",          // 0x0A DIK_9
        "0",          // 0x0B DIK_0
        "-",          // 0x0C DIK_MINUS
        "=",          // 0x0D DIK_EQUALS
        "Back",       // 0x0E DIK_BACK
        "Tab",        // 0x0F DIK_TAB
        "Q",          // 0x10 DIK_Q
        "W",          // 0x11 DIK_W
        "E",          // 0x12 DIK_E
        "R",          // 0x13 DIK_R
        "T",          // 0x14 DIK_T
        "Y",          // 0x15 DIK_Y
        "U",          // 0x16 DIK_U
        "I",          // 0x17 DIK_I
        "O",          // 0x18 DIK_O
        "P",          // 0x19 DIK_P
        "[",          // 0x1A DIK_LBRACKET
        "]",          // 0x1B DIK_RBRACKET
        "Enter",      // 0x1C DIK_RETURN
        "L Ctrl",     // 0x1D DIK_LCONTROL
        "A",          // 0x1E DIK_A
        "S",          // 0x1F DIK_S
        "D",          // 0x20 DIK_D
        "F",          // 0x21 DIK_F
        "G",          // 0x22 DIK_G
        "H",          // 0x23 DIK_H
        "J",          // 0x24 DIK_J
        "K",          // 0x25 DIK_K
        "L",          // 0x26 DIK_L
        ";",          // 0x27 DIK_SEMICOLON
        "'",          // 0x28 DIK_APOSTROPHE
        "`",          // 0x29 DIK_GRAVE
        "L Shift",    // 0x2A DIK_LSHIFT
        "\\",         // 0x2B DIK_BACKSLASH
        "Z",          // 0x2C DIK_Z
        "X",          // 0x2D DIK_X
        "C",          // 0x2E DIK_C
        "V",          // 0x2F DIK_V
        "B",          // 0x30 DIK_B
        "N",          // 0x31 DIK_N
        "M",          // 0x32 DIK_M
        ",",          // 0x33 DIK_COMMA
        ".",          // 0x34 DIK_PERIOD
        "/",          // 0x35 DIK_SLASH
        "R Shift",    // 0x36 DIK_RSHIFT
        "NP *",       // 0x37 DIK_MULTIPLY
        "L Alt",      // 0x38 DIK_LMENU
        "Space",      // 0x39 DIK_SPACE
        "Caps Lock",  // 0x3A DIK_CAPITAL
        "F1",         // 0x3B DIK_F1
        "F2",         // 0x3C DIK_F2
        "F3",         // 0x3D DIK_F3
        "F4",         // 0x3E DIK_F4
        "F5",         // 0x3F DIK_F5
        "F6",         // 0x40 DIK_F6
        "F7",         // 0x41 DIK_F7
        "F8",         // 0x42 DIK_F8
        "F9",         // 0x43 DIK_F9
        "F10",        // 0x44 DIK_F10
        "Num Lock",   // 0x45 DIK_NUMLOCK
        "Scroll",     // 0x46 DIK_SCROLL
        "NP 7",       // 0x47 DIK_NUMPAD7
        "NP 8",       // 0x48 DIK_NUMPAD8
        "NP 9",       // 0x49 DIK_NUMPAD9
        "NP -",       // 0x4A DIK_SUBTRACT
        "NP 4",       // 0x4B DIK_NUMPAD4
        "NP 5",       // 0x4C DIK_NUMPAD5
        "NP 6",       // 0x4D DIK_NUMPAD6
        "NP +",       // 0x4E DIK_ADD
        "NP 1",       // 0x4F DIK_NUMPAD1
        "NP 2",       // 0x50 DIK_NUMPAD2
        "NP 3",       // 0x51 DIK_NUMPAD3
        "NP 0",       // 0x52 DIK_NUMPAD0
        "NP .",       // 0x53 DIK_DECIMAL
        nullptr,      // 0x54
        nullptr,      // 0x55
        nullptr,      // 0x56
        "F11",        // 0x57 DIK_F11
        "F12",        // 0x58 DIK_F12
        // 0x59 - 0x9C: extended keys (not commonly bound)
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x59-0x5F
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x60-0x67
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x68-0x6F
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x70-0x77
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x78-0x7F
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x80-0x87
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x88-0x8F
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x90-0x97
        nullptr, nullptr, nullptr, nullptr,                                      // 0x98-0x9B
        "NP Enter",   // 0x9C DIK_NUMPADENTER
        "R Ctrl",     // 0x9D DIK_RCONTROL
        nullptr, nullptr,                                                        // 0x9E-0x9F
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xA0-0xA7
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xA8-0xAF
        nullptr, nullptr, nullptr, nullptr, nullptr,                             // 0xB0-0xB4
        "NP /",       // 0xB5 DIK_DIVIDE
        nullptr,      // 0xB6
        nullptr,      // 0xB7
        "R Alt",      // 0xB8 DIK_RMENU
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,           // 0xB9-0xBF
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,           // 0xC0-0xC6
        "Home",       // 0xC7 DIK_HOME
        "Up",         // 0xC8 DIK_UP
        "PgUp",       // 0xC9 DIK_PRIOR
        nullptr,      // 0xCA
        "Left",       // 0xCB DIK_LEFT
        nullptr,      // 0xCC
        "Right",      // 0xCD DIK_RIGHT
        nullptr,      // 0xCE
        "End",        // 0xCF DIK_END
        "Down",       // 0xD0 DIK_DOWN
        "PgDn",       // 0xD1 DIK_NEXT
        "Insert",     // 0xD2 DIK_INSERT
        "Delete",     // 0xD3 DIK_DELETE
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xD4-0xDB
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xDC-0xE3
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xE4-0xEB
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xEC-0xF3
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0xF4-0xFB
        nullptr, nullptr, nullptr, nullptr,                                      // 0xFC-0xFF
    };
    if (nKey < 256 && keyNames[nKey] != nullptr)
        return keyNames[nKey];
    return nullptr;
}
DWORD ZDirectInput::GetMouseBufferedData(int* pSumX, int* pSumY, ZDIBUFFER* pBuffer, unsigned int nBuffer) { 
    if (pSumX) *pSumX = m_nAccumMouseX;
    if (pSumY) *pSumY = m_nAccumMouseY;
    m_nAccumMouseX = 0;
    m_nAccumMouseY = 0;

    unsigned int nCount = 0;
    while (!m_MouseBuffer.empty() && nCount < nBuffer) {
        pBuffer[nCount++] = m_MouseBuffer.front();
        m_MouseBuffer.pop_front();
    }
    // if (nCount > 0) mlog("GetMouseBufferedData: returning %d button events\n", nCount);
    return nCount; 
}
bool ZDirectInput::GetImmediateData(DIMOUSESTATE2 *pdims2) { return false; }
bool ZDirectInput::GetJoystickData(DIJOYSTATE2* pjs) { return false; }
bool ZDirectInput::SetDeviceForcesXY(int nXForce, int nYForce) { return true; }

// ZSoundEngine stubs removed - now implemented in WasmSoundEngine.cpp

// RBspObject and RLenzFlare methods
void RBspObject::DrawSolidNode() {}
void RBspObject::InvalidateDynamicLightVertexBuffer() {}
void RBspObject::DrawLight(D3DLIGHT9* p) {}
bool RLenzFlare::Render(rvector& light_pos, rvector& centre_, class RBspObject* pbsp_) { return true; }
bool RLenzFlare::Render(rvector& centre_, RBspObject* pbsp_) { return true; }

// Debug statistics globals
#ifndef _DEBUG
int g_nPoly = 0, g_nCall = 0;
int g_nPickCheckPolygon = 0, g_nRealPickCheckPolygon = 0;
#endif

// MThread Stubs
MThread::MThread() {}
MThread::~MThread() {}
void MThread::Create() {}
void MThread::Destroy() {}

// MHttpSpooler Stubs
void MHttpSpooler::OnCreate() {}
void MHttpSpooler::OnDestroy() {}
void MHttpSpooler::Run() {}
// Post/Pop are inline in MHttpSpooler.h

// FileInfo Stubs
std::string GetMyDocumentsPath() { return "."; }

// MSignalEvent Stubs
// MSignalEvent Stubs - using cml implementation



// MAsyncHttp Stubs
MAsyncHttp::MAsyncHttp() {
    m_hInstance = NULL;
    m_hConnect = NULL;
    m_hRequest = NULL;
    m_nLastHttpStatusCode = 0;
    m_bTransferFinished = false;
    m_bVerbose = false;
}
MAsyncHttp::~MAsyncHttp() {}
bool MAsyncHttp::Get(const char* pszURL) { return false; } // Not implemented for WASM yet
void __stdcall MAsyncHttp::StatusCallback(HINTERNET hInternet,
    WIN_DWORD_PTR dwContext, unsigned long dwInternetStatus,
    void* lpStatusInfo, unsigned long dwStatusInfoLen) {}

// UPnP Stubs
UPnP::UPnP() {}
UPnP::~UPnP() {}
bool UPnP::Create(u16 Port) { return true; }
void UPnP::Destroy() {}
bool UPnP::GetIp() { return false; }



// blake2b implementation (replaces libsodium JS bridge for WASM)
#include "blake2.h"

extern "C" {
    int crypto_generichash_blake2b(unsigned char *out, size_t outlen,
        const unsigned char *in, unsigned long long inlen,
        const unsigned char *key, size_t keylen) {

        // Worker mode (stub server): plaintext bypass
        // The stub MatchServer does not verify passwords, so skip hashing.
        int isWorkerMode = EM_ASM_INT({
            var params = new URLSearchParams(window.location.search);
            return params.get('server_mode') === 'worker' ? 1 : 0;
        });

        if (isWorkerMode) {
            memset(out, 0, outlen);
            size_t copyLen = (size_t)inlen < outlen ? (size_t)inlen : outlen;
            memcpy(out, in, copyLen);
            return 0;
        }

        return blake2b(out, outlen, in, (size_t)inlen, key, keylen);
    }
}

// MUrl Stubs
#include "MUrl.h"
bool MUrl::GetPath(char* szPath, size_t nSize, const char* szURL) {
    if (szPath && nSize > 0) szPath[0] = 0;
    return false;
}

// MLex Stubs
#include "MLex.h"
char* MLex::GetOneArg(char* pszArg, char* pszOutArg) {
    if (pszOutArg) pszOutArg[0] = 0;
    return pszArg;
}
char* MLex::GetTwoArgs(char* pszArg, char* pszOutArg1, char* pszOutArg2) {
    if (pszOutArg1) pszOutArg1[0] = 0;
    if (pszOutArg2) pszOutArg2[0] = 0;
    return pszArg;
}

// RNavigationMesh stub
#include "RNavigationMesh.h"
void RNavigationMesh::Render() {}

// MListBox
#include "MListBox.h"
// If there are other missing MListBox symbols, add them here.
