// For the files in host/ only: the addresses for this platform, and how to use them.
#pragma once
#include "sublime.h"
#if defined(__linux__) && defined(__x86_64__)
#include "linux_x64_4215.h"
#else
#error "Sublime's addresses for this platform are not known yet: see Porting in docs/journey.md"
#endif

extern uintptr_t base; // where the program is loaded
#define AT(type, object, offset) (*(type *)((char *)(object) + (offset)))
#define FN(type, rva) ((type)(base + (rva)))
