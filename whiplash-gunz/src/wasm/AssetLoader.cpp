#include "AssetLoader.h"
#include "WasmConfig.h"
#include "MDebug.h"

// One path for startup, map, model and audio data. No browser storage required.
EM_JS(void, js_FetchAsset, (const char* url, const char* path, int requestId), {
    var urlStr = UTF8ToString(url);
    var pathStr = UTF8ToString(path);
    window['gunzFetchLocal'](urlStr).then(function(buffer) {
        var slash = pathStr.lastIndexOf('/');
        if (slash > 0) FS.mkdirTree(pathStr.slice(0, slash));
        FS.writeFile(pathStr, new Uint8Array(buffer));
        _OnAssetLoaded(requestId, 1);
    }).catch(function(err) {
        console.error('[Local data] ' + urlStr, err);
        _OnAssetLoaded(requestId, 0);
    });
});

extern "C" EMSCRIPTEN_KEEPALIVE
void OnAssetLoaded(int requestId, int success) {
    AssetLoader::Get().OnComplete(requestId, success != 0);
}

AssetLoader& AssetLoader::Get() {
    static AssetLoader instance;
    return instance;
}

int AssetLoader::Fetch(const char* url, const char* destPath) {
    int id = m_nextId++;
    m_requests[id] = { destPath, false, false };
    m_pending++;
    m_total++;

    mlog("AssetLoader::Fetch [%d] %s -> %s\n", id, url, destPath);
    js_FetchAsset(url, destPath, id);
    return id;
}

void AssetLoader::OnComplete(int requestId, bool success) {
    auto it = m_requests.find(requestId);
    if (it == m_requests.end()) return;

    it->second.done = true;
    it->second.success = success;
    m_pending--;

    mlog("AssetLoader::OnComplete [%d] %s (%s)\n",
        requestId, it->second.path.c_str(), success ? "ok" : "FAILED");
}

bool AssetLoader::IsComplete(int requestId) const {
    auto it = m_requests.find(requestId);
    return it != m_requests.end() && it->second.done;
}

bool AssetLoader::IsAllComplete() const {
    return m_pending == 0 && m_total > 0;
}

bool AssetLoader::WasSuccessful(int requestId) const {
    auto it = m_requests.find(requestId);
    return it != m_requests.end() && it->second.done && it->second.success;
}

float AssetLoader::GetProgress() const {
    if (m_total == 0) return 1.0f;
    return (float)(m_total - m_pending) / (float)m_total;
}

void AssetLoader::Reset() {
    m_requests.clear();
    m_nextId = 0;
    m_pending = 0;
    m_total = 0;
}

void AssetLoader::GetAssetBaseUrl(char* outBuf, int bufSize) {
    snprintf(outBuf, bufSize, "%s", GUNZ_ASSET_BASE_URL);
}
