#pragma once

// ============================================================================
// 兼容聚合头
//
// 原先 Core/main/custom_util.h 把三类互不相关的职责塞在同一个头里，已按职责拆开：
//   * 受控端残留进程 / 服务清理  -> Core/main/ControleeCleanup.h
//   * 错误码 / 异常码 -> 文案     -> Core/main/ErrorText.h
//   * 全屏窗口判定                -> Core/utils/System.h（与 CustomEnumWindows 同属窗口查询）
//
// 本头只做转发，供既有调用点（Main 项目）继续使用，不再新增声明。
// 新代码请直接包含上面对应的头文件。
// ============================================================================

#include "Core/main/ControleeCleanup.h"
#include "Core/main/ErrorText.h"
#include "Core/utils/System.h"
