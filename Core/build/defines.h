#pragma once
#define CAT_I(a, b) a##b
#define CAT(a, b) CAT_I(a, b)

#define Lasterr _LastError
#define ErrLabel CAT(Label, Lasterr)

#define CoreSetLastError(code) { Lasterr = code; goto ErrLabel; }
#if (_UNICODE)
#define __T(x)      L ## x
#else
#define __T(x)      x
#endif // _UNICODE
#define _T(x)       __T(x)

#define 不缩放 1
#define 等比例缩放 2
#define 拉伸至目标尺寸 3
#define CORE_SUCCESS				  0
#define CORE_UNKNOWN_ERROR			(-1  )
#define CORE_INVALID_ARG			  101
#define CORE_CONTROLER_NOT_OPENED	  201
#define CORE_CONTROLER_NOT_INJECTED	  202
#define CORE_FEATURE_NOT_ENABLED	  203
#define CORE_FILE_NOT_FOUND			  301
#define CORE_VIDEO_UNSUPPORTED_FORMAT 302
#define CORE_MISSING_DECODER          304
#define CORE_FFMPEG_ERROR             305
#define WM_SETOWNER			(WM_USER + 0x100)  // 自定义消息
#define WM_CONTROLERCRASH	(WM_USER + 0x101)  // 自定义消息
// 修改画面功能：每解码出一帧就向 Main 窗口投递一次
// wParam = Main::OnModifyVideoStreamVideoFrame（帧回调）的函数地址
#define WM_ONVIDEOFRAME		(WM_USER + 0x102)
#define WM_ONFETCHDEVICE	(WM_USER + 0x103)

#ifndef __Success
#define __Success Lasterr == CORE_SUCCESS
#endif // __Success
