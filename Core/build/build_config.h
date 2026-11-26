#pragma once

#if defined(_WIN32)
#define OS_WIN      1
#elif defined(__APPLE__) && (defined(__i386__) || defined(__ARMEL__))
#define OS_IOS      1
#elif defined(__APPLE__)
#define OS_MACOSX   1
#elif defined(__linux__)
#define OS_LINUX    1
#elif defined(__FreeBSD__)
#define OS_FREEBSD  1
#else
#error Please add support for your platform in build/build_config.h
#endif