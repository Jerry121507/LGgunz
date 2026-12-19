#include "WasmBridge.h"

#ifdef __EMSCRIPTEN__

#include <emscripten.h>

EM_JS(void, js_show_daily_bounty_code, (const char* code, int expiresInSec, int bpAmount,
    int kind, int boostPercent, int boostMinutes), {
    var bounty = window['gunzDailyBounty'];
    var show = bounty && bounty['show'];
    if (typeof show !== 'function') {
        console.warn('[DailyBounty] window.gunzDailyBounty.show is not available.');
        return;
    }

    var discordUrl = "";
    if (typeof window['gunzDailyBountyDiscordUrl'] === 'string') {
        discordUrl = window['gunzDailyBountyDiscordUrl'];
    } else if (typeof Module !== 'undefined' && typeof Module['gunzDailyBountyDiscordUrl'] === 'string') {
        discordUrl = Module['gunzDailyBountyDiscordUrl'];
    }

    try {
        show.call(bounty, UTF8ToString(code), discordUrl, expiresInSec, bpAmount,
            { kind: kind, boostPercent: boostPercent, boostMinutes: boostMinutes });
    } catch (e) {
        console.error('[DailyBounty] Failed to show daily bounty UI:', e);
    }
});

EM_JS(void, js_hide_daily_bounty, (), {
    var bounty = window['gunzDailyBounty'];
    var hide = bounty && bounty['hide'];
    if (typeof hide !== 'function') {
        return;
    }

    try {
        hide.call(bounty);
    } catch (e) {
        console.error('[DailyBounty] Failed to hide daily bounty UI:', e);
    }
});

extern "C" void WasmShowDailyBountyCode(const char* code, int expiresInSec, int bpAmount,
    int kind, int boostPercent, int boostMinutes)
{
    if (!code || code[0] == '\0')
        return;

    js_show_daily_bounty_code(code, expiresInSec, bpAmount, kind, boostPercent, boostMinutes);
}

extern "C" void WasmHideDailyBounty()
{
    js_hide_daily_bounty();
}

#endif
