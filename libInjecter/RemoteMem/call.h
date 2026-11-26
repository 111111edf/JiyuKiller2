#pragma once

// E8 call rel32 的读取/改写。
// 约束：只处理 `E8 rel32`（5 字节近调用）；目标是 32 位相对偏移，必须落在 ±2GB 内。
// 读写失败或约束不满足时返回 false / nullptr，不会留下写坏的字节。

// 返回 `call_E8` 处的调用目标；不是 E8 指令或读取失败时返回 nullptr。
void* GetCallTarget(void* call_E8);
// 把 `call_E8` 处的调用目标改为 lpFn；不是 E8、越界、写入失败时返回 false。
bool SetCallTarget(void* call_E8, void* lpFn);
