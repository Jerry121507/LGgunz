#include "WasmFileUtils.h"
#include "MZFileSystem.h"
#include "MDebug.h"
#include <emscripten.h>
#include <cstdio>

namespace WasmFileUtils {

static std::unique_ptr<MZFileSystem> g_FileSystem;
}

namespace RealSpace2 {
    extern MZFileSystem* g_pFileSystem;
}

namespace WasmFileUtils {

void UploadFile(const std::string& filename, const char* buffer, size_t size)
{
    mlog("UploadFile: %s, size: %zu bytes\n", filename.c_str(), size);
    
    // Write to Emscripten's virtual filesystem (MEMFS)
    // The file will be accessible via standard C FILE* operations
    FILE* fp = fopen(filename.c_str(), "wb");
    if (!fp) {
        mlog("ERROR: Failed to open %s for writing\n", filename.c_str());
        return;
    }
    
    size_t written = fwrite(buffer, 1, size, fp);
    fclose(fp);
    
    if (written != size) {
        mlog("ERROR: Failed to write complete file. Written: %zu, Expected: %zu\n", written, size);
        return;
    }
    
    mlog("Successfully uploaded %s to virtual filesystem\n", filename.c_str());
}

bool InitializeFileSystem(const std::string& basePath)
{
    mlog("Initializing MZFileSystem with base path: %s\n", basePath.c_str());
    
    g_FileSystem = std::make_unique<MZFileSystem>();
    
    if (!g_FileSystem->Create(basePath)) {
        mlog("ERROR: Failed to create MZFileSystem\n");
        g_FileSystem.reset();
        return false;
    }
    
    RealSpace2::g_pFileSystem = g_FileSystem.get();
    
    mlog("MZFileSystem initialized successfully\n");
    mlog("File count: %d\n", g_FileSystem->GetFileCount());
    
    return true;
}

MZFileSystem* GetFileSystem()
{
    return g_FileSystem.get();
}

}

// Emscripten bindings for JavaScript
extern "C" {

EMSCRIPTEN_KEEPALIVE
void wasm_upload_file(const char* filename, const char* buffer, int size)
{
    WasmFileUtils::UploadFile(filename, buffer, static_cast<size_t>(size));
}

EMSCRIPTEN_KEEPALIVE
int wasm_init_filesystem(const char* basePath)
{
    return WasmFileUtils::InitializeFileSystem(basePath) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
int wasm_get_file_count()
{
    auto* fs = WasmFileUtils::GetFileSystem();
    return fs ? fs->GetFileCount() : 0;
}

}
