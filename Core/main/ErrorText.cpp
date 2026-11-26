#include "Core/main/ErrorText.h"
#include "Core/build/defines.h"

LPCWSTR GetErrorMessage(DWORD errCode) {
    switch (errCode) {
        case CORE_SUCCESS: return L"执行成功";
        case CORE_UNKNOWN_ERROR: return L"未知错误";
        case CORE_CONTROLER_NOT_OPENED: return L"控制端未被打开，重新选择电子教室进程后重试。";
        case CORE_CONTROLER_NOT_INJECTED: return L"控制端未被注入，以管理员身份运行本程序，重新选择电子教室进程后重试。";
        case CORE_FEATURE_NOT_ENABLED: return L"需要先启用前置功能才可使用此功能。";
        case CORE_FILE_NOT_FOUND: return L"找不到文件，它可能已被移至别处或删除。";
        case CORE_VIDEO_UNSUPPORTED_FORMAT: return L"该视频文件格式不受支持、可能已损坏、或不是视频的文件。";
        case CORE_MISSING_DECODER: return L"缺少视频解码器插件或视频解码器插件不受支持，或者解码器插件被篡改或损坏，重新安装视频解码器插件后重试。\r\n注：没有解码器插件是无法载入视频的，只能载入部分格式的图片。";
        default: return L"";
    }
}

LPCWSTR GetExceptionReason(DWORD dwExceptionCode) {
    switch (dwExceptionCode) {
    case 0xC0000005:  // EXCEPTION_ACCESS_VIOLATION
        return L"访问违例（内存读写错误）";
    case 0xC0000008:  // EXCEPTION_INVALID_HANDLE
        return L"无效句柄";
    case 0xC0000006:  // EXCEPTION_IN_PAGE_ERROR
        return L"页错误（内存访问失败）";
    case 0xC000001D:  // EXCEPTION_ILLEGAL_INSTRUCTION
        return L"非法指令";
    case 0xC0000025:  // EXCEPTION_NONCONTINUABLE_EXCEPTION
        return L"不可继续的异常";
    case 0xC0000094:  // EXCEPTION_INT_DIVIDE_BY_ZERO
        return L"整数除零";
    case 0xC0000095:  // EXCEPTION_INT_OVERFLOW
        return L"整数溢出";
    case 0xC0000096:  // EXCEPTION_PRIV_INSTRUCTION
        return L"特权指令";
    case 0xC00000E5:  // EXCEPTION_ACCESS_VIOLATION_WRITE
        return L"写入访问违例";
    case 0xC00000FD:  // EXCEPTION_STACK_OVERFLOW
        return L"栈溢出";
    case 0xC0000100:  // EXCEPTION_STACK_OVERFLOW (some variants)
        return L"栈缓冲区溢出";
    case 0xC0000139:  // EXCEPTION_ENTRY_POINT_NOT_FOUND
        return L"入口点未找到";
    case 0xC000013A:  // EXCEPTION_DLL_NOT_FOUND
        return L"DLL未找到";
    case 0xC0000142:  // EXCEPTION_DLL_INIT_FAILED
        return L"DLL初始化失败";
    case 0xC00001A5:  // EXCEPTION_CPP_EXCEPTION
        return L"C++异常";
    case 0xC000008C:  // EXCEPTION_ARRAY_BOUNDS_EXCEEDED
        return L"数组越界";
    case 0x4000001F:  // EXCEPTION_WX86_BREAKPOINT
        return L"WOW64断点";
    case 0x80000003:  // EXCEPTION_BREAKPOINT
        return L"断点触发（调试）";
    case 0x80000004:  // EXCEPTION_SINGLE_STEP
        return L"单步跟踪（调试）";
    default:
        return L"未知异常";
    }
}
