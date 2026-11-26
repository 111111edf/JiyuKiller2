#pragma once
#include "build/build_config.h"
#if defined(OS_WIN)
#include "build/winsdk_config.h"
#include <windows.h>
#endif
#define BASE_IMPLEMENTATION
#define REMOTE
#define LOCAL