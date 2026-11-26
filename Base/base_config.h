// Copyright (c) 2012, NetEase Inc. All rights reserved.
//
// WRT
// 2012/5/4
//
// base config

#ifndef BASE_BASE_CONFIG_H_
#define BASE_BASE_CONFIG_H_

#include "port.h"

#if defined(OS_WIN)
#include "build/winsdk_config.h"
#include <windows.h>
#endif
#define DATA256 (256)
#define DATA512 (512)
#define DATA1K  (0x400)
#define DATA1M  (0x400 * 0x400)

#endif // BASE_BASE_CONFIG_H_
