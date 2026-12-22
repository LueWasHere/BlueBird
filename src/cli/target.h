#pragma once
#include <elf.h>

#if defined(__linux__) && defined(__x86_64__)
#define TARGET "linux-x86_64"
#define MACHINE EM_X86_64
#elif defined(__linux__) && defined(__aarch64__)
#define TARGET "linux-arm64"
#define MACHINE EM_AARCH64
#else
#define TARGET "unsupported"
#define MACHINE EM_NONE
#endif
