// WasmSoundEngine.cpp - Web Audio API implementation of ZSoundEngine for WASM
//
// Replaces ZSoundEngine.cpp (Windows/FMOD) and ZSoundFMod.cpp with a lightweight
// implementation that bridges to JavaScript's WebAudioManager via EM_ASM.
//
// Data flow: C++ reads WAV/OGG from VFS (MZFile) -> EM_ASM copies to JS ->
//            JS decodeAudioData -> AudioBuffer -> playback via Web Audio API

#include "WasmFMod.h" // Must be first: defines FSOUND_SAMPLE and blocks fmod.h
#include "stdafx.h"    // Gunz precompiled header (pulls in d3d9, RealSpace2, STL, etc.)
#include "WasmConfig.h"

#include <emscripten.h>
#ifdef R_OK
#undef R_OK
#endif

#include "RealSpace2.h"
#include "RMeshMgr.h"
#include "RMesh.h"
#include "RVisualMesh.h"
#include "Mint.h"
#include "Mint4Gunz.h"
#include "MMatchStageSetting.h"
#include "ZSoundEngine.h"
#include "ZGlobal.h"
#include "ZConfiguration.h"
#include "ZApplication.h"
#include "ZGame.h"
#include "ZGameInterface.h"
#include "MXml.h"
#include "MMatchItem.h"
#include "RBspObject.h"
#include "MMath.h"
#include "ZInitialLoading.h"
#include "ZCombatInterface.h"

_USING_NAMESPACE_REALSPACE2

extern ZGame* g_pGame;

// ── EM_JS audio helpers (Closure Compiler safe) ──

EM_JS(void, js_audio_register_buffer, (void* ptr, int len, int bufferId), {
    if (window.audioManager) {
        var data = new Uint8Array(HEAPU8.buffer, ptr, len).slice();
        window.audioManager.registerBuffer(bufferId, data);
    }
});

EM_JS(void, js_audio_register_stream, (void* ptr, int len, int streamId), {
    if (window.audioManager) {
        var data = new Uint8Array(HEAPU8.buffer, ptr, len).slice();
        window.audioManager.registerStream(streamId, data);
        window.audioManager._currentStreamId = streamId;
    }
});

// Loads a stream from a full CDN URL (constructed in C++ from GUNZ_ASSET_BASE_URL).
EM_JS(void, js_audio_load_stream_url, (const char* fullUrl, int streamId), {
    if (window.audioManager) {
        var url = UTF8ToString(fullUrl);
        window.audioManager.loadStreamFromUrl(streamId, url);
        window.audioManager._currentStreamId = streamId;
    }
});

// ── Constants ──

#define ZDEF_MINDISTANCE        300.0f
#define ZDEF_MAXDISTANCE        4000.0f
#define ZDEF_MAXDISTANCESQ      16000000.0f
#define ZDEF_MAX_DISTANCE_PRIORITY 100
#define ZDEF_ROLLFACTOR         1.0f

#define SOUNDEFFECT_DIR         "sound/effect/"
#define SOUNDEFFECT_XML         "sound/effect/effect.xml"
#define SOUNDNPC_DIR            "sound/npc/"
#define DEFAULT_SOUND_FRAME     30

// ── ID generators ──

static int g_nextBufferId = 1;
static int g_nextStreamId = 1;

// ── FSOUND_GetChannelsPlaying stub (used by ZScreenDebugger) ──

extern "C" {
    int FSOUND_GetChannelsPlaying() { return 0; }
}

// ── Music end callback support ──
// We track state in globals since MusicEndCallback is protected and can't be
// called from extern "C". The logic is duplicated from MusicEndCallback.

static ZSoundEngine* g_pMusicCallbackEngine = nullptr;
static bool g_bBattleMusic = false;
static MZFileSystem* g_pBattleMusicPfs = nullptr;

extern "C" {
    EMSCRIPTEN_KEEPALIVE
    void WasmAudio_OnMusicEnd() {
        if (g_pMusicCallbackEngine && g_bBattleMusic) {
            g_pMusicCallbackEngine->OpenMusic(BGMID_BATTLE, g_pBattleMusicPfs);
            g_pMusicCallbackEngine->PlayMusic();
        }
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// Constructor / Destructor
// ══════════════════════════════════════════════════════════════════════════════

ZSoundEngine::ZSoundEngine()
{
    m_pMusicBuffer = NULL;
    m_fEffectVolume = 1.0f;
    m_fMusicVolume = 0.0f;
    m_bEffectMute = false;
    m_bMusicMute = false;
    m_szOpenedMusicName[0] = 0;
    m_bSoundEnable = false;
    m_b3DSound = true;
    m_b3DSoundUpdate = false;
    m_bHWMixing = false;
    m_ListenerPos = rvector(0, 0, 0);
    m_bEffectVolControl = false;
    m_bBGMVolControl = false;
    m_fEffectVolFactor = 0;
    m_fEffectVolEnd = 0;
    m_fBGMVolFactor = 0;
    m_fBGMVolEnd = 0;
    m_bBattleMusic = false;
    m_pfs = NULL;
    m_bInverse = false;
    m_b8Bits = false;
    m_Time = 0;
    m_DelayTime = 1000 / DEFAULT_SOUND_FRAME;
    m_SoundFileName[0] = 0;
}

ZSoundEngine::~ZSoundEngine()
{
}

// ══════════════════════════════════════════════════════════════════════════════
// Create / Reset / Destroy
// ══════════════════════════════════════════════════════════════════════════════

bool ZSoundEngine::Create(HWND hwnd, bool bHWMixing, ZLoadingProgress* pLoading)
{
    m_bSoundEnable = true;

    // Initialize the JS WebAudioManager
    EM_ASM({
        if (window.audioManager) {
            window.audioManager.ensureContext();
        }
    });

    if (!LoadResource((char*)SOUNDEFFECT_XML, pLoading))
    {
        mlog("fail to load sound effect\n");
    }

    g_pMusicCallbackEngine = this;

    // Initialize volume/mute from config (constructor defaults are 0/false,
    // main.cpp would normally call SetMusicVolume(Z_AUDIO_BGM_VOLUME) after
    // Create(), but WasmMain doesn't — so read config here to match Windows behavior).
    m_fMusicVolume  = Z_AUDIO_BGM_VOLUME;
    m_fEffectVolume = Z_AUDIO_EFFECT_VOLUME;
    m_bMusicMute    = Z_AUDIO_BGM_MUTE;
    m_bEffectMute   = Z_AUDIO_EFFECT_MUTE;

    SetEffectVolume(m_fEffectVolume);
    SetMusicVolume(m_fMusicVolume);
    SetFramePerSecond(DEFAULT_SOUND_FRAME);
    SetInverseSound(Z_AUDIO_INVERSE);

    return true;
}

bool ZSoundEngine::Reset(HWND hwnd, bool bHWMixing)
{
    // Not needed for WASM (no hardware mode switching)
    return true;
}

void ZSoundEngine::Destroy()
{
    mlog("ZSoundEngine::Destroy\n");

    for (auto iter = m_SoundEffectSource.begin(); iter != m_SoundEffectSource.end(); ++iter)
    {
        SoundSource* pSS = iter->second;
        if (pSS && pSS->pFS) delete pSS->pFS;
        delete pSS;
    }
    m_SoundEffectSource.clear();

    for (auto iter = m_SoundEffectSource2D.begin(); iter != m_SoundEffectSource2D.end(); ++iter)
    {
        SoundSource* pSS = iter->second;
        if (pSS && pSS->pFS) delete pSS->pFS;
        delete pSS;
    }
    m_SoundEffectSource2D.clear();
    m_DelaySoundList.clear();
    ClearAmbientSound();

    StopMusic();
    CloseMusic();

    EM_ASM({
        if (window.audioManager) {
            window.audioManager.destroyAll();
        }
    });

    g_pMusicCallbackEngine = nullptr;
}

// ══════════════════════════════════════════════════════════════════════════════
// Sound Source Management
// ══════════════════════════════════════════════════════════════════════════════

FSOUND_SAMPLE* ZSoundEngine::GetFS(const char* szName, bool bHero)
{
    SoundSource* pSS = GetSoundSource(szName, bHero);
    if (pSS) return pSS->pFS;
    return NULL;
}

SoundSource* ZSoundEngine::GetSoundSource(const char* szName, bool bHero)
{
    SESMAP::iterator i;
    if (!bHero)
    {
        i = m_SoundEffectSource.find(string(szName));
        if (i == m_SoundEffectSource.end())
        {
            i = m_SoundEffectSource2D.find(string(szName));
            if (i == m_SoundEffectSource2D.end()) return NULL;
        }
    }
    else
    {
        i = m_SoundEffectSource2D.find(string(szName));
        if (i == m_SoundEffectSource2D.end())
        {
            i = m_SoundEffectSource.find(string(szName));
            if (i == m_SoundEffectSource.end()) return NULL;
        }
    }

    return i->second;
}

// ══════════════════════════════════════════════════════════════════════════════
// Resource Loading
// ══════════════════════════════════════════════════════════════════════════════

// Helper: Resolve audio file path with .opus -> .wav fallback.
// Returns true if a file was found, writing the full path into outPath.
static bool ResolveAudioPath(char* outPath, size_t outSize, const char* basePath, const char* name)
{
    static const char* extensions[] = { ".opus", ".wav" };
    MZFileSystem* pFileSystem = ZApplication::GetFileSystem();

    for (const char* ext : extensions)
    {
        snprintf(outPath, outSize, "%s%s%s", basePath, name, ext);
        MZFile mzf;
        if (mzf.Open(outPath, pFileSystem))
        {
            mzf.Close();
            return true;
        }
    }
    return false;
}

// Helper: Load an audio file from VFS and register with JS WebAudioManager.
// Accepts any format that the browser's decodeAudioData() supports (WAV, Opus, MP3, etc.).
static FSOUND_SAMPLE* LoadAudioToJS(const char* szFileName, int flags)
{
    MZFile mzf;
    MZFileSystem* pFileSystem = ZApplication::GetFileSystem();
    if (!mzf.Open(szFileName, pFileSystem))
    {
        mlog("[Audio] LoadAudioToJS: file not found in VFS: %s\n", szFileName);
        return nullptr;
    }

    int len = mzf.GetLength();
    char* buffer = new char[len];
    mzf.Read(buffer, len);
    mzf.Close();

    int bufferId = g_nextBufferId++;

    // Transfer audio data to JS and register with WebAudioManager
    js_audio_register_buffer(buffer, len, bufferId);

    delete[] buffer;

    FSOUND_SAMPLE* pFS = new FSOUND_SAMPLE();
    pFS->jsBufferId = bufferId;
    pFS->mode = flags;
    pFS->minDistance = ZDEF_MINDISTANCE;
    pFS->maxDistance = 1000000000.0f;
    return pFS;
}

// Helper: Resolve path with .opus/.wav fallback, then load and register with JS.
static FSOUND_SAMPLE* LoadAudioWithFallback(const char* basePath, const char* name, int flags)
{
    char szPath[256];
    if (!ResolveAudioPath(szPath, sizeof(szPath), basePath, name))
    {
        mlog("[Audio] LoadAudioWithFallback: no .opus or .wav found for %s%s\n", basePath, name);
        return nullptr;
    }
    return LoadAudioToJS(szPath, flags);
}

bool ZSoundEngine::LoadResource(char* pFileName_, ZLoadingProgress* pLoading)
{
    if (!m_bSoundEnable) return false;

    MXmlDocument Data;
    if (!Data.LoadFromFile(pFileName_, ZGetFileSystem()))
    {
        mlog("[Audio] Failed to load effect XML: %s\n", pFileName_);
        return false;
    }

    MXmlElement root, chr;
    float fTemp;
    char szSoundName[256];
    char szSoundFileName[256];
    int iType = 0;
    int nLoaded = 0, nFailed = 0;

    root = Data.GetDocumentElement();
    int iCount = root.GetChildNodeCount();

    for (int i = 0; i < iCount; ++i)
    {
        if (pLoading && (i % 10 == 0))
            pLoading->UpdateAndDraw(float(i) / float(iCount));

        chr = root.GetChildNode(i);
        chr.GetTagName(szSoundName);
        if (szSoundName[0] == '#') continue;

        chr.GetAttribute(szSoundName, "NAME");

        // Resolve audio path: prefer .opus, fall back to .wav
        if (!ResolveAudioPath(szSoundFileName, sizeof(szSoundFileName), SOUNDEFFECT_DIR, szSoundName))
        {
            nFailed++;
            continue;
        }

        chr.GetAttribute(&iType, "type", 0);

        FSOUND_SAMPLE* pFS = NULL;
        FSOUND_SAMPLE* pFS2 = NULL;

        int flag = FSOUND_SIGNED | FSOUND_MONO | FSOUND_16BITS;

        switch (iType)
        {
        case 0: // 3D only
            flag |= FSOUND_HW3D;
            pFS = LoadAudioToJS(szSoundFileName, flag);
            break;

        case 1: // 2D only
            flag |= FSOUND_2D;
            pFS2 = LoadAudioToJS(szSoundFileName, flag);
            break;

        case 2: // Both 3D and 2D
            pFS = LoadAudioToJS(szSoundFileName, flag | FSOUND_HW3D);
            pFS2 = LoadAudioToJS(szSoundFileName, flag | FSOUND_2D);
            break;

        case 3: // Stereo 2D
            flag = (flag & ~FSOUND_MONO) | FSOUND_STEREO | FSOUND_2D;
            pFS2 = LoadAudioToJS(szSoundFileName, flag);
            break;

        case 4: // Loop 2D
            pFS2 = LoadAudioToJS(szSoundFileName, FSOUND_LOOP_NORMAL | FSOUND_NORMAL | FSOUND_2D);
            break;

        case 5: // Loop Stereo 2D
            pFS2 = LoadAudioToJS(szSoundFileName, FSOUND_LOOP_NORMAL | FSOUND_SIGNED | FSOUND_STEREO | FSOUND_16BITS | FSOUND_2D);
            break;

        case 6: // Loop 3D
            pFS = LoadAudioToJS(szSoundFileName, FSOUND_LOOP_NORMAL | FSOUND_NORMAL);
            break;
        }

        // Register 3D source
        if (pFS)
        {
            float minDist = ZDEF_MINDISTANCE;
            float maxDist = ZDEF_MAXDISTANCE;
            if (chr.GetAttribute(&fTemp, "MINDISTANCE")) minDist = fTemp;

            pFS->minDistance = minDist;

            SoundSource* pSS = new SoundSource;
            pSS->pFS = pFS;
            pSS->fMaxDistance = maxDist;
            m_SoundEffectSource.insert(SESMAP::value_type(szSoundName, pSS));
            nLoaded++;
        }

        // Register 2D source
        if (pFS2)
        {
            SoundSource* pSS = new SoundSource;
            pSS->pFS = pFS2;
            m_SoundEffectSource2D.insert(SESMAP::value_type(szSoundName, pSS));
            nLoaded++;
        }

        if (!pFS && !pFS2) nFailed++;
    }

    strcpy_safe(m_SoundFileName, pFileName_);
    mlog("[Audio] Loaded %d effects, %d failed\n", nLoaded, nFailed);
    return true;
}

bool ZSoundEngine::Reload()
{
    mlog("Reload Sound Sources...\n");
    for (auto iter = m_SoundEffectSource.begin(); iter != m_SoundEffectSource.end(); ++iter)
    {
        SoundSource* pSS = iter->second;
        if (pSS && pSS->pFS) delete pSS->pFS;
        delete pSS;
    }
    m_SoundEffectSource.clear();

    for (auto iter = m_SoundEffectSource2D.begin(); iter != m_SoundEffectSource2D.end(); ++iter)
    {
        SoundSource* pSS = iter->second;
        if (pSS && pSS->pFS) delete pSS->pFS;
        delete pSS;
    }
    m_SoundEffectSource2D.clear();

    return LoadResource(m_SoundFileName);
}

bool ZSoundEngine::SetSamplingBits(bool b8Bits)
{
    if (b8Bits == m_b8Bits) return true;
    m_b8Bits = b8Bits;
    return Reload();
}

// ══════════════════════════════════════════════════════════════════════════════
// Sound Playback
// ══════════════════════════════════════════════════════════════════════════════

int ZSoundEngine::PlaySE(FSOUND_SAMPLE* pFS, const rvector& pos, int Priority, bool bPlayer, bool bLoop)
{
    if (!m_bSoundEnable || m_bEffectMute || !pFS) return -1;

    bool is3D = !(pFS->mode & FSOUND_2D);
    // masterGain handles m_fEffectVolume globally; only apply per-instance scaling here
    float vol = bPlayer ? 0.6f : 1.0f;

    int channelId = EM_ASM_INT({
        if (!window.audioManager) return -1;
        return window.audioManager.play($0, $1, $2, $3, $4, $5, $6, $7, $8);
    }, pFS->jsBufferId, is3D ? 1 : 0,
       pos.x, pos.y, pos.z,
       (int)(vol * 255), Priority, bLoop ? 1 : 0,
       pFS->minDistance);

    return channelId;
}

int ZSoundEngine::PlaySound(const char* Name, const rvector& pos, bool bHero, bool bLoop, DWORD dwDelay)
{
    if (!m_bSoundEnable) return 0;
    if (!m_b3DSoundUpdate) return 0;

    SoundSource* pSS = GetSoundSource(Name, bHero);
    if (!pSS) return 0;

    int priority = 0;
    if (!CheckCulling(Name, pSS, pos, bHero, &priority)) return 0;

    if (dwDelay > 0)
    {
        DelaySound DS;
        DS.dwDelay = dwDelay + GetGlobalTimeMS();
        DS.pSS = pSS;
        DS.pos = pos;
        DS.priority = priority;
        DS.bPlayer = bHero;
        m_DelaySoundList.push_back(DS);
        return 0;
    }

    FSOUND_SAMPLE* pFS = pSS->pFS;
    if (!pFS) return 0;

    return PlaySE(pFS, pos, priority, bHero, bLoop);
}

void ZSoundEngine::PlaySoundElseDefault(const char* Name, const char* NameDefault, const rvector& pos, bool bHero, bool bLoop, DWORD dwDelay)
{
    if (!m_bSoundEnable) return;
    if (!m_b3DSoundUpdate) return;

    SoundSource* pSS = GetSoundSource(Name, bHero);
    if (!pSS)
    {
        pSS = GetSoundSource(NameDefault, bHero);
        if (!pSS) return;
    }

    int priority = 0;
    if (!CheckCulling(Name, pSS, pos, bHero, &priority)) return;

    if (dwDelay > 0)
    {
        DelaySound DS;
        DS.dwDelay = dwDelay + GetGlobalTimeMS();
        DS.pSS = pSS;
        DS.pos = pos;
        DS.priority = priority;
        DS.bPlayer = bHero;
        m_DelaySoundList.push_back(DS);
        return;
    }

    FSOUND_SAMPLE* pFS = pSS->pFS;
    if (!pFS) return;

    PlaySE(pFS, pos, priority, bHero, bLoop);
}

int ZSoundEngine::PlaySound(const char* Name, bool bLoop, DWORD dwDelay)
{
    if (!m_bSoundEnable) return 0;

    SoundSource* pSS = GetSoundSource(Name, true);
    if (!pSS) {
        mlog("[Audio] PlaySound: source not found for '%s'\n", Name);
        return 0;
    }

    if (dwDelay > 0)
    {
        DelaySound DS;
        DS.dwDelay = dwDelay + GetGlobalTimeMS();
        DS.pSS = pSS;
        DS.priority = 200;
        DS.bPlayer = true;
        m_DelaySoundList.push_back(DS);
        return 0;
    }

    FSOUND_SAMPLE* pFS = pSS->pFS;
    if (!pFS) return 0;

    return PlaySE(pFS, rvector(0, 0, 0), 200, true, bLoop);
}

bool ZSoundEngine::CheckCulling(const char* szName, SoundSource* pSS, const rvector& vSoundPos, bool bHero, int* pnoutPriority)
{
    auto vec = vSoundPos - m_ListenerPos;
    float fDistSq = MagnitudeSq(vec);

    if (!bHero)
    {
        if (fDistSq > (pSS->fMaxDistance * pSS->fMaxDistance))
            return false;
    }

    u32 nNowTime = GetGlobalTimeMS();
    if ((nNowTime - pSS->nLastPlayedTime) < 10)
    {
        if (strncmp("fx_dash", szName, 7))
            return false;
    }
    pSS->nLastPlayedTime = nNowTime;

    if (pnoutPriority)
    {
        *pnoutPriority = (int)((1 - fDistSq / pSS->fMaxDistance) * ZDEF_MAX_DISTANCE_PRIORITY);
    }

    return true;
}

void ZSoundEngine::StopSound(int iChannel)
{
    if (!m_bSoundEnable) return;
    EM_ASM({
        if (window.audioManager) window.audioManager.stopChannel($0);
    }, iChannel);
}

void ZSoundEngine::StopLoopSound()
{
    // Not critical for initial implementation
}

// ══════════════════════════════════════════════════════════════════════════════
// Weapon & Impact Sounds
// ══════════════════════════════════════════════════════════════════════════════

void ZSoundEngine::PlaySEFire(MMatchItemDesc* pDesc, float x, float y, float z, bool bPlayer)
{
    if (!m_bSoundEnable || !pDesc) return;

    if (pDesc->m_nType == MMIT_RANGE || pDesc->m_nType == MMIT_CUSTOM)
    {
        char* szSndName = pDesc->m_szFireSndName;
        if (bPlayer)
        {
            char szBuffer[64];
            sprintf_safe(szBuffer, "%s_2d", szSndName);
            PlaySoundElseDefault(szBuffer, "we_rifle_fire_2d", rvector(x, y, z), bPlayer);
        }
        PlaySoundElseDefault(szSndName, "we_rifle_fire", rvector(x, y, z), bPlayer);
    }
}

void ZSoundEngine::PlaySEDryFire(MMatchItemDesc* pDesc, float x, float y, float z, bool bPlayer)
{
    if (!m_bSoundEnable || !pDesc) return;
    PlaySound("762arifle_dryfire", rvector(x, y, z), bPlayer, false);
}

void ZSoundEngine::PlaySEReload(MMatchItemDesc* pDesc, float x, float y, float z, bool bPlayer)
{
    if (!m_bSoundEnable || !pDesc) return;

    if (pDesc->m_nType == MMIT_RANGE)
    {
        char* szSndName = pDesc->m_szReloadSndName;
        if (bPlayer)
        {
            char szBuffer[64];
            sprintf_safe(szBuffer, "%s_2d", szSndName);
            PlaySoundElseDefault(szBuffer, "we_rifle_reload_2d", rvector(x, y, z), bPlayer);
        }
        PlaySoundElseDefault(szSndName, "we_rifle_reload", rvector(x, y, z), bPlayer);
    }
}

void ZSoundEngine::PlaySERicochet(float x, float y, float z)
{
    if (!m_bSoundEnable) return;
    PlaySound("ricochet_concrete01", rvector(x, y, z), false, false);
}

void ZSoundEngine::PlaySEHitObject(float x, float y, float z, RBSPPICKINFO& info_)
{
    if (!m_bSoundEnable) return;

    static const char* base_snd_name = "fx_bullethit_mt_";
    static char buffer[256];

    if (!info_.pNode)
        return;

    RMATERIAL* material_info = ZGetGame()->GetWorld()->GetBsp()->GetMaterial(info_.pNode, info_.nIndex);
    if (!material_info)
        return;

    const char* temp = material_info->Name.c_str();
    size_t size = strlen(temp);

    int index = (int)(size - 1);
    while (index >= 2)
    {
        if (temp[index--] == 't' && temp[index--] == 'm')
        {
            index += 4;
            break;
        }
    }

    if (index <= 2)
    {
        PlaySound("fx_bullethit_mt_con", rvector(x, y, z), false, false);
        return;
    }

    strcpy_safe(buffer, base_snd_name);
    strncat_safe(buffer, temp + index, size - index);

    PlaySoundElseDefault(buffer, "fx_bullethit_mt_con", rvector(x, y, z));
}

void ZSoundEngine::PlaySEHitBody(float x, float y, float z)
{
    if (!m_bSoundEnable) return;
    PlaySound("fx_bullethit_mt_fsh", rvector(x, y, z), false, false);
}

// ══════════════════════════════════════════════════════════════════════════════
// Sound Query
// ══════════════════════════════════════════════════════════════════════════════

bool ZSoundEngine::isPlayAble(char* name)
{
    if (!m_bSoundEnable) return false;
    if (m_SoundEffectSource.find(name) != m_SoundEffectSource.end()) return true;
    if (m_SoundEffectSource2D.find(name) != m_SoundEffectSource2D.end()) return true;
    return false;
}

bool ZSoundEngine::isPlayAbleMtrl(char* name)
{
    if (!m_bSoundEnable) return false;
    if (!name || !name[0]) return false;

    int len = (int)strlen(name);

    for (auto& [key, val] : m_SoundEffectSource)
    {
        if (strncmp(key.c_str(), name, len) == 0)
            return true;
    }
    for (auto& [key, val] : m_SoundEffectSource2D)
    {
        if (strncmp(key.c_str(), name, len) == 0)
            return true;
    }
    return false;
}

// ══════════════════════════════════════════════════════════════════════════════
// BGM (Background Music)
// ══════════════════════════════════════════════════════════════════════════════

const char* ZSoundEngine::GetBGMFileName(int nBgmIndex)
{
    static char m_stSndFileName[MAX_BGM][64] = {
        "Intro Retake2(D-R).ogg",
        "Theme Rock(D).ogg",
        "HardBgm3 Vanessa Retake(D).ogg",
        "HardBgm(D).ogg",
        "HardTech(D).ogg",
        "HardCore(D).ogg",
        "Ryswick style.ogg",
        "El-tracaz.ogg",
        "Industrial technolism.ogg",
        "Fin.ogg"
    };

    static char szFileName[256] = "";
#define BGM_FOLDER "Sound/BGM/"

    int nRealBgmIndex = nBgmIndex;
    if ((nBgmIndex >= BGMID_BATTLE) && (nBgmIndex < BGMID_FIN))
        nRealBgmIndex = RandomNumber(BGMID_BATTLE, BGMID_FIN - 1);

    sprintf_safe(szFileName, "%s%s", BGM_FOLDER, m_stSndFileName[nRealBgmIndex]);
    return szFileName;
}

bool ZSoundEngine::OpenMusic(int nBgmIndex, MZFileSystem* pfs)
{
    if (!m_bSoundEnable) return false;

    m_pfs = pfs;
    m_bBattleMusic = (nBgmIndex == BGMID_BATTLE);

    // Sync global state for extern "C" music end callback
    g_bBattleMusic = m_bBattleMusic;
    g_pBattleMusicPfs = pfs;

    // For battle music: always force a fresh random pick by clearing the dedup guard.
    // Without this, if RandomNumber happens to pick the same filename that just finished,
    // OpenMusic(const char*, ...) would return early and PlayMusic() would replay the
    // old stream indefinitely.
    if (nBgmIndex == BGMID_BATTLE)
        m_szOpenedMusicName[0] = 0;

    char szFileName[256];
    strcpy_safe(szFileName, GetBGMFileName(nBgmIndex));

    return OpenMusic(szFileName, pfs);
}

bool ZSoundEngine::OpenMusic(const char* szFileName, MZFileSystem* pfs)
{
    if (!m_bSoundEnable) return false;

    m_pfs = pfs;
    if (!strcmp(m_szOpenedMusicName, szFileName)) return false;
    if (m_szOpenedMusicName[0] != 0) CloseMusic();
    strcpy_safe(m_szOpenedMusicName, szFileName);

    int streamId = g_nextStreamId++;

    // Primary path: on-demand URL fetch from CDN (no bgm.mrs preload needed)
    // JS will fetch the OGG from GUNZ_ASSET_BASE + szFileName asynchronously.
    // Fallback path: if the file is already in VFS (e.g. bgm.mrs was loaded),
    // pass the raw bytes to JS instead so it can decode immediately.
    MZFile mzf;
    if (mzf.Open(szFileName, pfs))
    {
        // VFS path: bgm.mrs was loaded, transfer bytes synchronously
        int len = mzf.GetLength();
        m_pMusicBuffer = new char[len];
        mzf.Read(m_pMusicBuffer, len);

        js_audio_register_stream(m_pMusicBuffer, len, streamId);

        mlog("[Audio] Music from VFS: %s (stream %d, %d bytes)\n", szFileName, streamId, len);
    }
    else
    {
        // On-demand path: construct full CDN URL in C++ and delegate fetch to JS
        char fullUrl[512];
        snprintf(fullUrl, sizeof(fullUrl), "%s%s", GUNZ_ASSET_BASE_URL, szFileName);
        js_audio_load_stream_url(fullUrl, streamId);

        mlog("[Audio] Music on-demand: %s (stream %d)\n", szFileName, streamId);
    }

    return true;
}

void ZSoundEngine::CloseMusic()
{
    if (!m_bSoundEnable) return;
    if (m_szOpenedMusicName[0] == 0) return;
    m_szOpenedMusicName[0] = 0;

    EM_ASM({
        if (window.audioManager) window.audioManager.stopStream();
    });

    if (m_pMusicBuffer)
    {
        delete[] m_pMusicBuffer;
        m_pMusicBuffer = NULL;
    }
}

void ZSoundEngine::PlayMusic(bool bLoop)
{
    if (!m_bSoundEnable || m_bMusicMute) return;

    bool actualLoop = m_bBattleMusic ? false : bLoop;

    EM_ASM({
        if (window.audioManager) window.audioManager.playStream($0);
    }, actualLoop ? 1 : 0);

    SetMusicVolume(m_fMusicVolume);
}

void ZSoundEngine::StopMusic()
{
    if (!m_bSoundEnable) return;
    EM_ASM({
        if (window.audioManager) window.audioManager.stopStream();
    });
}

void ZSoundEngine::SetMusicVolume(float fVolume)
{
    if (!m_bSoundEnable) return;
    m_fMusicVolume = fVolume;
    EM_ASM({
        if (window.audioManager) window.audioManager.setMusicVolume($0);
    }, (int)(fVolume * 255));
}

float ZSoundEngine::GetMusicVolume()
{
    return m_fMusicVolume;
}

void ZSoundEngine::SetMusicMute(bool b)
{
    if (b == m_bMusicMute) return;
    m_bMusicMute = b;
    if (!m_bSoundEnable) return;

    if (b)
        StopMusic();
    else
    {
        PlayMusic(true);
    }
}

void ZSoundEngine::MusicEndCallback(void* pCallbackContext)
{
    ZSoundEngine* pSoundEngine = (ZSoundEngine*)pCallbackContext;
    if (pSoundEngine->m_bBattleMusic)
    {
        pSoundEngine->OpenMusic(BGMID_BATTLE, pSoundEngine->m_pfs);
        pSoundEngine->PlayMusic();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// Per-Frame Update
// ══════════════════════════════════════════════════════════════════════════════

void ZSoundEngine::Run()
{
    DWORD currentTime = GetGlobalTimeMS();
    if ((currentTime - m_Time) < m_DelayTime) return;
    m_Time = currentTime;

    if (!m_bSoundEnable) return;
    if (!m_b3DSoundUpdate) return;

    if (g_pGame)
    {
        rvector Pos = RCameraPosition;
        ZCharacter* pInterestCharacter = ZGetGameInterface()->GetCombatInterface()->GetTargetCharacter();
        if (pInterestCharacter != NULL)
        {
            Pos = pInterestCharacter->GetPosition();
            Pos.z += 170.f;
        }

        rvector Orientation = Normalized(Pos - RCameraPosition);
        rvector right = CrossProduct(Orientation, RCameraUp);

        UpdateAmbSound(Pos, right);

        // Process delayed sounds
        for (auto iter = m_DelaySoundList.begin(); iter != m_DelaySoundList.end();)
        {
            DelaySound& DS = *iter;
            if (DS.dwDelay < m_Time)
            {
                PlaySE(DS.pSS->pFS, DS.pos, DS.priority, DS.bPlayer);
                iter = m_DelaySoundList.erase(iter);
                continue;
            }
            ++iter;
        }

        m_ListenerPos = Pos;

        // Update listener position in WebAudioManager
        float fx = m_bInverse ? -Orientation.x : Orientation.x;
        float fy = m_bInverse ? -Orientation.y : Orientation.y;
        float fz = Orientation.z;

        EM_ASM({
            if (window.audioManager)
                window.audioManager.setListenerPosition($0, $1, $2, $3, $4, $5, 0, 0, 1);
        }, Pos.x, Pos.y, Pos.z, fx, fy, fz);
    }

    // Volume ramping
    if (m_bEffectVolControl)
    {
        m_fEffectVolume += m_fEffectVolFactor;
        if ((m_fEffectVolFactor > 0 && m_fEffectVolume >= m_fEffectVolEnd) ||
            (m_fEffectVolFactor < 0 && m_fEffectVolume <= m_fEffectVolEnd))
        {
            m_fEffectVolume = m_fEffectVolEnd;
            m_bEffectVolControl = false;
        }
        SetEffectVolume(m_fEffectVolume);
    }

    if (m_bBGMVolControl)
    {
        m_fMusicVolume += m_fBGMVolFactor;
        if ((m_fBGMVolFactor > 0 && m_fMusicVolume >= m_fBGMVolEnd) ||
            (m_fBGMVolFactor < 0 && m_fMusicVolume <= m_fBGMVolEnd))
        {
            m_fMusicVolume = m_fBGMVolEnd;
            m_bBGMVolControl = false;
        }
        SetMusicVolume(m_fMusicVolume);
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// Ambient Sounds
// ══════════════════════════════════════════════════════════════════════════════

void ZSoundEngine::SetAmbientSoundBox(char* Name, rvector& pos1, rvector& pos2, bool b2d)
{
    AmbSound AS;
    AS.type = AS_AABB;
    AS.type |= b2d ? AS_2D : AS_3D;
    AS.pSS = GetSoundSource(Name, b2d);
    if (!AS.pSS) return;

    strcpy_safe(AS.szSoundName, Name);
    AS.iChannel = -1;
    AS.pos[0] = pos1;
    AS.pos[1] = pos2;
    AS.center = (pos1 + pos2) * 0.5f;
    AS.dx = AS.pos[1].x - AS.center.x;
    AS.dy = AS.pos[1].y - AS.center.y;
    AS.dz = AS.pos[1].z - AS.center.z;
    m_AmbientSoundList.push_back(AS);

    if (!b2d && AS.pSS->pFS)
    {
        auto vec = rvector(AS.dx, AS.dy, AS.dz);
        float length = Magnitude(vec);
        AS.pSS->pFS->minDistance = length * 0.1f;
        AS.pSS->pFS->maxDistance = length;
    }
}

void ZSoundEngine::SetAmbientSoundSphere(char* Name, rvector& pos, float radius, bool b2d)
{
    AmbSound AS;
    AS.type = AS_SPHERE;
    AS.type |= b2d ? AS_2D : AS_3D;
    AS.pSS = GetSoundSource(Name, b2d);
    if (!AS.pSS) return;

    strcpy_safe(AS.szSoundName, Name);
    AS.iChannel = -1;
    AS.radius = radius;
    AS.center = pos;
    m_AmbientSoundList.push_back(AS);

    if (!b2d && AS.pSS->pFS)
    {
        AS.pSS->pFS->minDistance = radius * 0.1f;
        AS.pSS->pFS->maxDistance = radius;
    }
}

void ZSoundEngine::ClearAmbientSound()
{
    for (auto iter = m_AmbientSoundList.begin(); iter != m_AmbientSoundList.end();)
    {
        AmbSound* AS = &(*iter);
        if (AS->iChannel != -1)
        {
            StopSound(AS->iChannel);
            AS->iChannel = -1;
        }
        iter = m_AmbientSoundList.erase(iter);
    }
}

void ZSoundEngine::UpdateAmbSound(rvector& Pos, rvector& Ori)
{
    for (auto iter = m_AmbientSoundList.begin(); iter != m_AmbientSoundList.end(); ++iter)
    {
        AmbSound* AS = &(*iter);
        if (!AS) continue;

        float t = GetArea(Pos, *AS);

        if (t <= 0)
        {
            if (AS->iChannel != -1)
            {
                StopSound(AS->iChannel);
                AS->iChannel = -1;
            }
            continue;
        }

        if (AS->iChannel == -1)
        {
            AS->iChannel = PlaySE(AS->pSS->pFS, AS->center, 150, true);
        }

        if (AS->iChannel != -1)
        {
            // masterGain handles m_fEffectVolume; only ambient attenuation factor here
            float vol = t;
            SetEffectVolume(AS->iChannel, vol);
        }
    }
}

#define AS_TA_ATTENUATION_RATIO_SQ 0.7f
#define AS_TB_ATTENUATION_RATIO_SQ 0.1f
#define AS_TA_AMP_COEFFICIENT 5.0f
#define AS_TB_AMP_COEFFICIENT 1.5f

float ZSoundEngine::GetArea(rvector& Pos, AmbSound& a)
{
    if (a.type & AS_AABB)
    {
        float dX = fabs(Pos.x - a.center.x);
        float dY = fabs(Pos.y - a.center.y);
        float dZ = fabs(Pos.z - a.center.z);
        if (dX < a.dx && dY < a.dy && dZ < a.dz)
        {
            float coeff = (a.type & AS_2D) ? AS_TA_AMP_COEFFICIENT : AS_TB_AMP_COEFFICIENT;
            float val = (a.dx - dX) / a.dx * (a.dy - dY) / a.dy * (a.dz - dZ) / a.dz * coeff;
            return val < 1.0f ? val : 1.0f;
        }
        return -1;
    }
    else if (a.type & AS_SPHERE)
    {
        auto vec = a.center - Pos;
        float length = Magnitude(vec);
        float radius = a.radius;
        if (length >= radius) return -1;
        float ratio = (a.type & AS_2D) ? AS_TA_ATTENUATION_RATIO_SQ : AS_TB_ATTENUATION_RATIO_SQ;
        float sacred = radius * ratio;
        if (length <= sacred) return 1;
        return (radius - length) / (radius - sacred);
    }
    return -1;
}

// ══════════════════════════════════════════════════════════════════════════════
// Volume Control
// ══════════════════════════════════════════════════════════════════════════════

void ZSoundEngine::SetEffectVolume(float fVolume)
{
    m_fEffectVolume = fVolume;
    EM_ASM({
        if (window.audioManager) window.audioManager.setEffectVolume($0);
    }, (int)(fVolume * 255));
}

void ZSoundEngine::SetEffectVolume(int iChannel, float fVolume)
{
    EM_ASM({
        if (window.audioManager) window.audioManager.setChannelVolume($0, $1);
    }, iChannel, (int)(fVolume * 255));
}

void ZSoundEngine::SetEffectMute(bool b)
{
    m_bEffectMute = b;
}

void ZSoundEngine::Set3DSoundUpdate(bool b)
{
    m_b3DSoundUpdate = b;
    if (!b)
    {
        EM_ASM({
            if (window.audioManager) window.audioManager.stopAllEffects();
        });
    }
}

void ZSoundEngine::SetVolumeControlwithDuration(float fStartPercent, float fEndPercent, DWORD dwDuration, bool bEffect, bool bBGM)
{
    m_bEffectVolControl = bEffect;
    m_bBGMVolControl = bBGM;

    DWORD currentTime = GetGlobalTimeMS();
    DWORD endTime = currentTime + dwDuration;
    int nUpdate = (endTime - currentTime) / m_DelayTime;
    if (nUpdate <= 0) nUpdate = 1;

    if (bEffect && !m_bEffectMute)
    {
        float startEffectVol = fStartPercent * m_fEffectVolume;
        m_fEffectVolEnd = fEndPercent * m_fEffectVolume;
        m_fEffectVolFactor = (m_fEffectVolEnd - startEffectVol) / nUpdate;
        m_fEffectVolume = startEffectVol;
    }

    if (bBGM && !m_bMusicMute)
    {
        float startBGMVol = fStartPercent * m_fMusicVolume;
        m_fBGMVolEnd = fEndPercent * m_fMusicVolume;
        m_fBGMVolFactor = (m_fBGMVolEnd - startBGMVol) / nUpdate;
        m_fMusicVolume = startBGMVol;
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// NPC Sounds (minimal - Quest mode support)
// ══════════════════════════════════════════════════════════════════════════════

bool ZSoundEngine::LoadNPCResource(MQUEST_NPC nNPC, ZLoadingProgress* pLoading)
{
    // Load NPC sounds from VFS
    int flag = FSOUND_SIGNED | FSOUND_MONO | FSOUND_16BITS | FSOUND_HW3D;

    for (int i = 0; i < NPC_SOUND_END; i++)
    {
        MQuestNPCInfo* pNPCInfo = ZGetQuest()->GetNPCCatalogue()->GetInfo(nNPC);
        if (!pNPCInfo) return false;
        if (pNPCInfo->szSoundName[i][0] == 0) continue;

        char szSoundFileName[256] = "";
        if (!ResolveAudioPath(szSoundFileName, sizeof(szSoundFileName), SOUNDNPC_DIR, pNPCInfo->szSoundName[i]))
            continue;

        FSOUND_SAMPLE* pFS = LoadAudioToJS(szSoundFileName, flag);
        if (pFS)
        {
            pFS->minDistance = 500.0f;

            SoundSource* pSS = new SoundSource;
            pSS->pFS = pFS;
            pSS->fMaxDistance = ZDEF_MAXDISTANCE;
            m_SoundEffectSource.insert(SESMAP::value_type(szSoundFileName, pSS));
        }
    }

    m_ASManager.insert(nNPC);
    return true;
}

void ZSoundEngine::ReleaseNPCResources()
{
    // NPC sound sources are cleaned up in Destroy()
}

void ZSoundEngine::PlayNPCSound(MQUEST_NPC nNPC, MQUEST_NPC_SOUND nSound, rvector& pos, bool bMyKill)
{
    MQuestNPCInfo* pNPCInfo = ZGetQuest()->GetNPCCatalogue()->GetInfo(nNPC);
    if (!pNPCInfo) return;

    if (pNPCInfo->szSoundName[nSound][0] != 0)
    {
        char szSoundFileName[256] = "";
        if (!ResolveAudioPath(szSoundFileName, sizeof(szSoundFileName), SOUNDNPC_DIR, pNPCInfo->szSoundName[nSound]))
            return;

        int nChannel = PlaySound(szSoundFileName, pos, false, false);
        if (nChannel > 0)
        {
            // Native: FSOUND_3D_SetMinMaxDistance(channel, bMyKill ? 3500 : 500, ZDEF_MAXDISTANCE).
            // A kill made by the local player stays audible from much farther away.
            float fMinDistance = bMyKill ? 3500.0f : 500.0f;
            EM_ASM({
                if (window.audioManager) window.audioManager.setChannelDistance($0, $1);
            }, nChannel, fMinDistance);
        }
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// Device Enumeration (stubs - not meaningful for WebAudio)
// ══════════════════════════════════════════════════════════════════════════════

int ZSoundEngine::GetEnumDeviceCount()
{
    return 1;
}

const char* ZSoundEngine::GetDeviceDescription(int index)
{
    return "Web Audio";
}
