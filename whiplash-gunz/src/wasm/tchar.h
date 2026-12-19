#pragma once
// Minimal tchar.h stub for WASM/Linux builds.
// Provides the small subset of TCHAR macros used in this codebase.
// On Windows the real SDK tchar.h is used instead.
#include <string.h>
typedef char TCHAR;
#define _T(x)    x
#define TEXT(x)  x
#define _tcslen  strlen
#define _tcscpy  strcpy
#define _tcscat  strcat
#define _tcscmp  strcmp
#define _tcsncmp strncmp
#define _tcsncpy strncpy
#define _tcstoul strtoul
#define _tcstol  strtol
#define _tprintf printf
#define _stprintf sprintf
