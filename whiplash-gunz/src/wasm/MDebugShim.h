// MDebug.h stub for WASM builds
// This header provides minimal definitions to replace game-specific debug utilities

#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <netinet/in.h>
#include <arpa/inet.h>

#ifndef _WINDOWS_BASE_TYPES_
#define _WINDOWS_BASE_TYPES_
typedef uint32_t DWORD;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef long LONG;
typedef uint32_t UINT;
typedef int32_t INT;
typedef DWORD* LPDWORD;
typedef long LONG;
typedef LONG* LPLONG;
typedef char* LPSTR;
typedef const char* LPCSTR;
#define CP_ACP 0
#ifndef _BOOL_DEFINED
#define _BOOL_DEFINED
typedef int BOOL;
#endif
typedef void* HWND;
typedef void* HMODULE;
typedef void* HINSTANCE;
typedef void* LPVOID;
typedef void VOID;
typedef void* LPUNKNOWN;
typedef float FLOAT;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef intptr_t LRESULT;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LONG_PTR;
typedef const char* LPCTSTR;
typedef unsigned long ULONG;

#ifndef VK_F1
#define VK_LBUTTON        0x01
#define VK_RBUTTON        0x02
#define VK_CANCEL         0x03
#define VK_MBUTTON        0x04
#define VK_BACK           0x08
#define VK_TAB            0x09
#define VK_CLEAR          0x0C
#define VK_RETURN         0x0D
#define VK_SHIFT          0x10
#define VK_CONTROL        0x11
#define VK_MENU           0x12
#define VK_PAUSE          0x13
#define VK_CAPITAL        0x14
#define VK_ESCAPE         0x1B
#define VK_SPACE          0x20
#define VK_PRIOR          0x21
#define VK_NEXT           0x22
#define VK_END            0x23
#define VK_HOME           0x24
#define VK_LEFT           0x25
#define VK_UP             0x26
#define VK_RIGHT          0x27
#define VK_DOWN           0x28
#define VK_SELECT         0x29
#define VK_PRINT          0x2A
#define VK_EXECUTE        0x2B
#define VK_SNAPSHOT       0x2C
#define VK_INSERT         0x2D
#define VK_DELETE         0x2E
#define VK_HELP           0x2F
#define VK_F1             0x70
#define VK_F2             0x71
#define VK_F3             0x72
#define VK_F4             0x73
#define VK_F5             0x74
#define VK_F6             0x75
#define VK_F7             0x76
#define VK_F8             0x77
#define VK_F9             0x78
#define VK_F10            0x79
#define VK_F11            0x7A
#define VK_F12            0x7B
#define VK_KANA             0x15
#define VK_HANGEUL          0x15
#define VK_JUNJA            0x17
#define VK_FINAL            0x18
#define VK_HANJA            0x19
#define VK_KANJI            0x19
#define VK_CONVERT          0x1C
#define VK_NONCONVERT       0x1D
#define VK_ACCEPT           0x1E
#define VK_MODECHANGE       0x1F
#define VK_OEM_2            0xBF
#define VK_PROCESSKEY       0xE5
#define VK_NUMPAD0          0x60
#define VK_NUMPAD1          0x61
#define VK_NUMPAD2          0x62
#define VK_NUMPAD3          0x63
#define VK_NUMPAD4          0x64
#define VK_NUMPAD5          0x65
#define VK_NUMPAD6          0x66
#define VK_NUMPAD7          0x67
#define VK_NUMPAD8          0x68
#define VK_NUMPAD9          0x69
#endif

#ifndef _LARGE_INTEGER_DEFINED
#define _LARGE_INTEGER_DEFINED
typedef union _LARGE_INTEGER {
    struct {
        uint32_t LowPart;
        int32_t  HighPart;
    } u;
    int64_t QuadPart;
} LARGE_INTEGER;
#endif

#ifndef _HRESULT_DEFINED
#define _HRESULT_DEFINED
typedef long HRESULT;
#endif

#define TRUE 1
#define FALSE 0
#define CALLBACK
#define WINAPI
#define __stdcall
#define STDMETHODCALLTYPE
#define STDMETHOD(method) virtual HRESULT STDMETHODCALLTYPE method
#define STDMETHOD_(type, method) virtual type STDMETHODCALLTYPE method
#define PURE = 0

extern uint64_t (*GetGlobalTimeMS)();

inline BOOL QueryPerformanceCounter(LARGE_INTEGER* lpPerformanceCount) {
    if (lpPerformanceCount) lpPerformanceCount->QuadPart = (long long)GetGlobalTimeMS() * 1000;
    return TRUE;
}
inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* lpFrequency) {
    if (lpFrequency) lpFrequency->QuadPart = 1000000;
    return TRUE;
}

inline BOOL GetClientRect(HWND hWnd, void* lpRect) { return TRUE; }
inline BOOL ScreenToClient(HWND hWnd, void* lpPoint) { return TRUE; }
inline BOOL ClientToScreen(HWND hWnd, void* lpPoint) { return TRUE; }
inline HWND GetParent(HWND hWnd) { return nullptr; }
typedef short SHORT;
inline SHORT GetKeyState(int nVirtKey) { return 0; }
inline BOOL FlashWindow(HWND hWnd, BOOL bInvert) { return TRUE; }
typedef struct tagPOINT {
    LONG x;
    LONG y;
} POINT, *PPOINT, *LPPOINT;
inline BOOL SetCursorPos(int X, int Y) { return TRUE; }
#define CP_UTF8 65001

#ifndef SUCCEEDED
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#endif
#ifndef FAILED
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#endif
#ifndef S_OK
#define S_OK ((HRESULT)0L)
#endif
#ifndef S_FALSE
#define S_FALSE ((HRESULT)1L)
#endif
#ifndef E_FAIL
#define E_FAIL ((HRESULT)0x80004005L)
#endif
#ifndef E_NOINTERFACE
#define E_NOINTERFACE ((HRESULT)0x80004002L)
#endif
#ifndef E_NOTIMPL
#define E_NOTIMPL ((HRESULT)0x80004001L)
#endif
#ifndef E_OUTOFMEMORY
#define E_OUTOFMEMORY ((HRESULT)0x8007000EL)
#endif
#ifndef E_INVALIDARG
#define E_INVALIDARG ((HRESULT)0x80070057L)
#endif

#ifndef _GUID_DEFINED_
#define _GUID_DEFINED_
typedef struct _GUID {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t  Data4[8];
} GUID;
typedef GUID IID;
typedef GUID REFIID;
#endif

#ifndef NULL
#define NULL 0
#endif

#endif
#define OutputDebugString(str) printf("%s", str)

// #ifdef __EMSCRIPTEN__
// #error "WASM MDebug.h IS INCLUDED"

// Logging - release builds: completely eliminated at preprocessor level (no strings in binary)
#include "SafeString.h"
#undef mlog
#undef MLog
#ifdef _PUBLISH
#define mlog(...)  ((void)0)
#define MLog(...)  ((void)0)
#define DMLog(...) ((void)0)
#else
void mlog(const char* format, ...);  // defined in WasmStubs.cpp
#define MLog  mlog
#define DMLog mlog
#endif

// String function mappings
#define _strnicmp strncasecmp
#define strnicmp strncasecmp
#define _strdup strdup
// String function overloading stubs
inline char* _strupr_s(char* s, size_t l) { for (char* p = s; *p; ++p) *p = toupper(*p); return s; }
inline char* _strupr_s(char* s) { for (char* p = s; *p; ++p) *p = toupper(*p); return s; }
inline char* _strlwr_s(char* s, size_t l) { for (char* p = s; *p; ++p) *p = tolower(*p); return s; }
inline char* _strlwr_s(char* s) { for (char* p = s; *p; ++p) *p = tolower(*p); return s; }
inline int strcat_s(char* d, size_t l, const char* s) { strcat(d, s); return 0; }
inline int strcat_s(char* d, const char* s) { strcat(d, s); return 0; }
inline int strncpy_s(char* d, size_t l, const char* s, size_t n) { strncpy(d, s, n); return 0; }
inline int strncpy_s(char* d, size_t l, const char* s) { strncpy(d, s, l); return 0; }
inline int strncpy_s(char* d, const char* s, size_t n) { strncpy(d, s, n); return 0; }
inline int strcpy_s(char* d, size_t l, const char* s) { strcpy(d, s); return 0; }
#define wsprintf sprintf

// Process Priority Stubs
#define ABOVE_NORMAL_PRIORITY_CLASS 0x00008000
#define NORMAL_PRIORITY_CLASS       0x00000020
inline void* GetCurrentProcess() { return nullptr; }
inline BOOL SetPriorityClass(void* hProcess, DWORD dwPriorityClass) { return TRUE; }

#define WM_USER 0x0400
#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_SETCURSOR 0x0020
#define WM_KEYDOWN 0x0100
#define WM_CHANGE_GAMESTATE (WM_USER + 25)
#define SW_SHOWNORMAL 1
#define SW_SHOWNORMAL 1

typedef struct tagRECT {
    LONG left;
    LONG top;
    LONG right;
    LONG bottom;
} RECT, *PRECT, *LPRECT;
#define _RECT_DEFINED
#define VK_RETURN 0x0D // Enter key

inline BOOL GetWindowRect(HWND hWnd, LPRECT lpRect) {
    if (lpRect) {
        lpRect->left = 0; lpRect->top = 0;
        lpRect->right = 1920; lpRect->bottom = 1080;
    }
    return TRUE;
}

inline UINT WinExec(LPCSTR lpCmdLine, UINT uCmdShow) { return 32; }
extern BOOL PostMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
inline LRESULT SendMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) { return 0; }
inline LRESULT DefWindowProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) { return 0; }
inline BOOL GetCursorPos(LPPOINT lpPoint) { if(lpPoint) { lpPoint->x=0; lpPoint->y=0; } return TRUE; }
inline BOOL ScreenToClient(HWND hWnd, LPPOINT lpPoint) { return TRUE; }

#include <ctime>
inline int _strtime_s(char* buffer, size_t numberOfElements) {
    if (!buffer || numberOfElements < 9) return -1;
    time_t t = time(NULL);
    struct tm *tm_info = localtime(&t);
    strftime(buffer, numberOfElements, "%H:%M:%S", tm_info);
    return 0;
}
template <size_t size>
inline int _strtime_s(char (&buffer)[size]) {
    return _strtime_s(buffer, size);
}

// Key name declaration (Conflict with MVK.h)
// void GetKeyName(char* szName, int nSize, int nKey, bool bExtended);

// Forward declaration of time provider

#ifndef _MAX_PATH
#define _MAX_PATH 260
#endif

inline int fopen_s(FILE** pFile, const char *filename, const char *mode) {
    if (!pFile) return -1;
    *pFile = fopen(filename, mode);
    return *pFile ? 0 : -1;
}


// Profiling declarations (implemented in WasmStubs.cpp)
void MBeginProfile(int nIndex, const char* szName);
inline char MBeginProfile(const char* szName) { MBeginProfile(0, szName); return 0; }
void MEndProfile(int nIndex);

// Missing Virtual Key codes
#ifndef VK_BACK
#define VK_BACK         0x08
#define VK_TAB          0x09
#define VK_RETURN       0x0D
#define VK_ESCAPE       0x1B
#define VK_HOME         0x24
#define VK_LEFT         0x25
#define VK_UP           0x26
#define VK_RIGHT        0x27
#define VK_DOWN         0x28
#define VK_END          0x23
#define VK_DELETE       0x2E
#define VK_NONCONVERT   0x1D
#define VK_SHIFT        0x10
#define VK_CONTROL      0x11
#define VK_MENU         0x12  // Alt key
#endif

// Forward declaration of time provider
#include "GlobalTypes.h"
#define GetTickCount() ((DWORD)GetGlobalTimeMS())
#define timeGetTime() ((DWORD)GetGlobalTimeMS())

#ifndef _ASSERT
#define _ASSERT(expression) \
    do { \
        if (!(expression)) { \
            printf("[ASSERT FAILED] %s:%d - %s\n", __FILE__, __LINE__, #expression); \
        } \
    } while (0)
#endif

#ifndef MASSERT
#define MASSERT(x) _ASSERT(x)
#endif

// IME Stubs for Mint2
typedef struct tagCANDIDATELIST {
    DWORD dwSize;
    DWORD dwStyle;
    DWORD dwCount;
    DWORD dwSelection;
    DWORD dwPageStart;
    DWORD dwPageSize;
    DWORD dwOffset[1];
} CANDIDATELIST, *PCANDIDATELIST, *LPCANDIDATELIST;

#define ATTR_INPUT                0x00
#define ATTR_TARGET_CONVERTED     0x01
#define ATTR_CONVERTED            0x02
#define ATTR_TARGET_NOTCONVERTED  0x03
#define ATTR_INPUT_ERROR          0x04
#define ATTR_FIXEDCONVERTED       0x05

// DirectInput Stubs for GunZ
struct ZDIBUFFER {
    unsigned char nKey;
    bool bPressed;
};

typedef void* LPDIRECTINPUT8;
typedef void* LPDIRECTINPUTDEVICE8;
typedef void* LPDIRECTINPUTEFFECT;

typedef struct _DIDEVICEINSTANCE {
    DWORD dwSize;
    char  tszInstanceName[260];
    char  tszProductName[260];
} DIDEVICEINSTANCE;

typedef struct _DIDEVICEOBJECTINSTANCE {
    DWORD dwSize;
    char  tszName[260];
} DIDEVICEOBJECTINSTANCE;

typedef struct _DIMOUSESTATE2 {
    char rgbButtons[8];
} DIMOUSESTATE2;

typedef struct _DIJOYSTATE2 {
    char rgbButtons[128];
} DIJOYSTATE2;

// Networking Stubs (forward declarations)
class MCommand;
class MCommandManager;
class MCommandBuilder;
class MCommObject;
class MCommandCommunicator;

typedef uintptr_t SOCKET;
#define INVALID_SOCKET ((SOCKET)(~0))
#define SOCKET_ERROR (-1)




#define _CRT_WARN 1
#define _RPT0(rptno, msg) mlog(msg)
#define _RPT1(rptno, msg, arg1) mlog(msg, arg1)


// Debug statistics globals (used in ZScreenDebugger.cpp)
// Map them here if they are missing from RBspObject
#ifndef _DEBUG
extern int g_nPoly, g_nCall;
extern int g_nPickCheckPolygon, g_nRealPickCheckPolygon;
#endif


