#pragma once

#ifdef __EMSCRIPTEN__

extern "C" void WasmShowDailyBountyCode(const char* code, int expiresInSec, int bpAmount,
    int kind, int boostPercent, int boostMinutes);
extern "C" void WasmHideDailyBounty();

#endif
