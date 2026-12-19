#pragma once

// WasmFMod.h - Concrete FMOD type definitions for the WASM build.
// This replaces the opaque FMOD 3.74 types with lightweight structs
// that hold Web Audio API buffer handles.
//
// Only included by WasmSoundEngine.cpp. All other files use FSOUND_SAMPLE*
// as an opaque pointer via the forward declaration in ZSoundEngine.h.

// Prevent real fmod.h from being included (it would conflict with our definitions)
#define _FMOD_H_

struct FSOUND_SAMPLE {
    int          jsBufferId;   // ID into WebAudioManager's buffer map
    unsigned int mode;         // FMOD-compatible mode flags
    float        minDistance;
    float        maxDistance;
};

struct FSOUND_STREAM {
    int          jsStreamId;   // ID into WebAudioManager's stream map
    unsigned int mode;
};

// FMOD mode constants used by LoadResource type parsing
#ifndef FSOUND_LOOP_OFF
#define FSOUND_LOOP_OFF      0x00000001
#define FSOUND_LOOP_NORMAL   0x00000002
#define FSOUND_8BITS         0x00000008
#define FSOUND_16BITS        0x00000010
#define FSOUND_MONO          0x00000020
#define FSOUND_STEREO        0x00000040
#define FSOUND_SIGNED        0x00000100
#define FSOUND_HW3D          0x00001000
#define FSOUND_2D            0x00002000
#define FSOUND_LOADMEMORY    0x00008000
#define FSOUND_HW2D          0x00080000
#define FSOUND_NORMAL        (FSOUND_16BITS | FSOUND_SIGNED | FSOUND_MONO)
#define FSOUND_FREE          -1
#define FSOUND_ALL           -3
#endif

// Stub for FSOUND_GetChannelsPlaying (used by ZScreenDebugger)
extern "C" { int FSOUND_GetChannelsPlaying(); }
