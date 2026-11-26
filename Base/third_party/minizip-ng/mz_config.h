#ifndef MZ_CONFIG_H
#define MZ_CONFIG_H

// Fixed configuration for the vendored minizip-ng integration.
// The original project generates this file with CMake; base builds it with
// both MSVC and CMake, so the platform feature set is expressed directly here.

#if defined(_WIN32)
#  define HAVE_DIRENT_H 0
#  define HAVE_SYS_DIRENT_H 0
#  define HAVE_INTTYPES_H 1
#  define HAVE_STDINT_H 1
#  define HAVE_PDIR 0
#  define HAVE_FSEEKO 0
#  define HAVE_SYMLINK 0
#  define HAVE_READLINK 0
#else
#  define HAVE_DIRENT_H 1
#  define HAVE_SYS_DIRENT_H 0
#  define HAVE_INTTYPES_H 1
#  define HAVE_STDINT_H 1
#  define HAVE_PDIR 1
#  define HAVE_FSEEKO 1
#  define HAVE_SYMLINK 1
#  define HAVE_READLINK 1
#endif

#endif
