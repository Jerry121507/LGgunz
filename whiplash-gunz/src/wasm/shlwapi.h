#pragma once
#include <cstring>

inline void PathSearchAndQualify(const char* src, char* dst, size_t size) {
    strncpy(dst, src, size);
}

inline bool PathRemoveFileSpec(char* path) {
    char* last = strrchr(path, '/');
    if (!last) last = strrchr(path, '\\');
    if (last) {
        *last = 0;
        return true;
    }
    return false;
}
