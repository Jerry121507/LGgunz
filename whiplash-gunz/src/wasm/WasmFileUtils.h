#pragma once

#include <string>
#include <cstddef>

// Helper functions for WASM file system operations
namespace WasmFileUtils {

// Upload a file to Emscripten's virtual filesystem (MEMFS)
// Called from JavaScript after FileReader reads the file
void UploadFile(const std::string& filename, const char* buffer, size_t size);

// Initialize the MZFileSystem with the uploaded MRS archive
bool InitializeFileSystem(const std::string& basePath);

}
