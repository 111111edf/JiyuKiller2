#include "call.h"

#include <cstdint>

#include "RemoteMem/remotememoryIO.h"
using namespace RemoteMemory;

namespace {

constexpr BYTE    kOpcodeCallRel32   = 0xE8;
constexpr INT_PTR kCallInstructionSize = 5;   // E8 + rel32

// 读取 E8 操作码；读取失败或不是 E8 时返回 false（避免直接解引用野指针）
bool ReadCallOpcode(void* call_E8) {
    BYTE opcode = 0;
    return call_E8 && LocalReadMemory(call_E8, &opcode, sizeof(opcode)) && opcode == kOpcodeCallRel32;
}

} // namespace

void* GetCallTarget(void* call_E8) {
    if (!ReadCallOpcode(call_E8)) return nullptr;
    int32_t rel32 = 0;
    if (!LocalReadMemory(reinterpret_cast<BYTE*>(call_E8) + 1, &rel32, sizeof(rel32))) return nullptr;
    return reinterpret_cast<BYTE*>(call_E8) + kCallInstructionSize + rel32;
}

bool SetCallTarget(void* call_E8, void* lpFn) {
    if (!lpFn || !ReadCallOpcode(call_E8)) return false;
    const INT_PTR delta = reinterpret_cast<INT_PTR>(lpFn) -
                          (reinterpret_cast<INT_PTR>(call_E8) + kCallInstructionSize);
    if (delta < INT32_MIN || delta > INT32_MAX) return false;   // 超出 rel32 范围，写下去就是跳飞
    const int32_t rel32 = static_cast<int32_t>(delta);
    if (!LocalWriteMemory(reinterpret_cast<BYTE*>(call_E8) + 1, &rel32, sizeof(rel32))) return false;
    // 代码已改，其他核可能还持有旧指令，必须刷新
    FlushInstructionCache(GetCurrentProcess(), call_E8, static_cast<SIZE_T>(kCallInstructionSize));
    return true;
}
