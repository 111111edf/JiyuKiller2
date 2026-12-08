#ifndef UI_RENDER_D3D11_COMPOSITION_H_
#define UI_RENDER_D3D11_COMPOSITION_H_

#pragma once

// DirectComposition interfaces are declared only when the SDK target is
// Windows 8 or newer. The project targets Windows 7 as well, so the version
// macros are raised only while including the header and restored afterwards.
// The runtime entry point is loaded dynamically (dcomp.dll), therefore the
// binary still runs on Windows 7 where composition is unavailable.

#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif

#if defined(NTDDI_VERSION) && (NTDDI_VERSION < NTDDI_WIN8)
#define UI_RESTORE_NTDDI 1
#define UI_SAVED_NTDDI NTDDI_VERSION
#undef NTDDI_VERSION
#define NTDDI_VERSION NTDDI_WIN8
#endif

#if defined(_WIN32_WINNT) && (_WIN32_WINNT < _WIN32_WINNT_WIN8)
#define UI_RESTORE_WINNT 1
#define UI_SAVED_WINNT _WIN32_WINNT
#undef _WIN32_WINNT
#define _WIN32_WINNT _WIN32_WINNT_WIN8
#endif

#include <dcomp.h>

#ifdef UI_RESTORE_NTDDI
#undef NTDDI_VERSION
#define NTDDI_VERSION UI_SAVED_NTDDI
#undef UI_SAVED_NTDDI
#undef UI_RESTORE_NTDDI
#endif

#ifdef UI_RESTORE_WINNT
#undef _WIN32_WINNT
#define _WIN32_WINNT UI_SAVED_WINNT
#undef UI_SAVED_WINNT
#undef UI_RESTORE_WINNT
#endif

#endif // UI_RENDER_D3D11_COMPOSITION_H_
