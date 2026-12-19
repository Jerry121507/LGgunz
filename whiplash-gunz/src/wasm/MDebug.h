// MDebug.h stub for WASM builds
// This header provides minimal definitions to replace game-specific debug utilities

#pragma once

#ifdef __EMSCRIPTEN__
// #error "WASM MDebug.h IS INCLUDED"

// mlog/MLog/DMLog are set up by MDebugShim.h (force-included before all files).
// Apply the same _PUBLISH logic here for files that include this header directly.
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

// _ASSERT macro - simplified for WASM
#ifndef _ASSERT
#define _ASSERT(expression) \
    do { \
        if (!(expression)) { \
            printf("[ASSERT FAILED] %s:%d - %s\n", __FILE__, __LINE__, #expression); \
        } \
    } while (0)
#endif

#define _CRT_WARN 1
#define _RPT0(rptno, msg) mlog(msg)
#define _RPT1(rptno, msg, arg1) mlog(msg, arg1)

#else
// On native builds, include the real MDebug.h if it exists
// (This path might need to be adjusted based on actual project structure)
#error "MDebug.h stub should only be used for WASM builds"
#endif
