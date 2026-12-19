#pragma once
#include <cstdint>

struct _finddata_t {
    uint32_t attrib;
    int64_t  time_create;
    int64_t  time_access;
    int64_t  time_write;
    uint64_t size;
    char     name[260];
};

inline intptr_t _findfirst(const char* pattern, struct _finddata_t* data) { return -1; }
inline int _findnext(intptr_t handle, struct _finddata_t* data) { return -1; }
inline int _findclose(intptr_t handle) { return 0; }

#define _A_SUBDIR 0x10
