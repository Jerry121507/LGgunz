#pragma once
// Stub stdafx.h for WASM build
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#ifndef ASSERT
#define ASSERT(x) _ASSERT(x)
#endif

#define _QUEST
#define _QUEST_ITEM
#define _MONSTER_BIBLE

#include <strings.h>
#define _stricmp strcasecmp
