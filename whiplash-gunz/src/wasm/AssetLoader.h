#pragma once
#include <string>
#include <unordered_map>
#include <emscripten.h>

class AssetLoader {
public:
    static AssetLoader& Get();

    // Read data from the local package asynchronously.
    int Fetch(const char* url, const char* destPath);

    bool IsComplete(int requestId) const;
    bool IsAllComplete() const;
    bool WasSuccessful(int requestId) const;
    int  GetPendingCount() const { return m_pending; }
    int  GetTotalCount() const { return m_total; }
    float GetProgress() const;

    void OnComplete(int requestId, bool success);
    void Reset();

    static void GetAssetBaseUrl(char* outBuf, int bufSize);

private:
    struct Request {
        std::string path;
        bool done;
        bool success;
    };

    int m_nextId = 0;
    int m_pending = 0;
    int m_total = 0;
    std::unordered_map<int, Request> m_requests;
};
