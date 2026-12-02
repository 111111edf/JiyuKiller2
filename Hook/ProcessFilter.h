#pragma once
#include <Windows.h>
#include <winternl.h>
#include <cstddef>
#include <cstring>

// NtQuerySystemInformation(SystemProcessInformation, ...) 结果缓冲区过滤器。
//
// 成功时缓冲区里是一条按 NextEntryOffset 串起来的 SYSTEM_PROCESS_INFORMATION 链：
//   * NextEntryOffset 是相对当前条目起点的字节偏移，最后一项为 0；
//   * 条目里的 ImageName.Buffer 是指向缓冲区内部的绝对指针（名字通常紧跟在线程
//     数组之后），不是相对偏移。
// 所以“删除条目”不能只改链：条目左移后必须同步修正 ImageName.Buffer，并把上一个
// 保留条目的 NextEntryOffset 改成新距离、最后一项置 0。本文件只负责这件底层搬运，
// 具体删哪些条目由调用方的谓词决定。
namespace ProcessFilter {

struct Result {
    ULONG removed   = 0;     // 删除的条目数
    ULONG kept      = 0;     // 保留的条目数；0 表示结果里没有任何条目
    bool  malformed = false; // 输入链表在某个条目处损坏，已按损坏点截断
};

// 就地删除 buffer 中 predicate(entry) 为 true 的条目。
//   buffer     原函数写入的缓冲区，容量为 bufferSize 字节
//   bufferSize 缓冲区容量
//   usedSize   指向原函数写回的 ReturnLength，可为空
// 只要 kept > 0 就保证结果仍是一条合法链表，并把 *usedSize 更新为过滤后的长度；
// 链表损坏时停在损坏点（此前保留的条目仍然合法），不再继续解析。
template <typename Predicate>
inline Result RemoveEntries(void* buffer, ULONG bufferSize, ULONG* usedSize, Predicate predicate) {
    Result result;
    if (!buffer || bufferSize < sizeof(SYSTEM_PROCESS_INFORMATION)) {
        result.malformed = true;
        return result;
    }

    // ReturnLength 缺失或不自洽（过小、超出容量）时退回缓冲区容量：
    // 按容量处理不会越界，且链尾由 NextEntryOffset == 0 判定，不会读到链外的数据。
    ULONG used = bufferSize;
    if (usedSize && *usedSize >= sizeof(SYSTEM_PROCESS_INFORMATION) && *usedSize <= bufferSize)
        used = *usedSize;

    BYTE* base = static_cast<BYTE*>(buffer);
    BYTE* writePos = base;                 // 下一个保留条目的写入位置
    SYSTEM_PROCESS_INFORMATION* lastKept = nullptr;
    ULONG_PTR offset = 0;
    while (used - offset >= sizeof(SYSTEM_PROCESS_INFORMATION)) {
        auto* entry = reinterpret_cast<SYSTEM_PROCESS_INFORMATION*>(base + offset);
        const ULONG_PTR remaining = used - offset;
        // 必须在 memmove 之前读取：条目左移时目标区可能与源条目开头重叠，
        // 搬运完成后 entry 指向的字节已经变成搬过去的内容。
        const ULONG nextOffset = entry->NextEntryOffset;
        // 最后一项用 remaining：ReturnLength 有效时它就是条目真实长度。
        const ULONG_PTR span = nextOffset ? nextOffset : remaining;
        if (span < sizeof(SYSTEM_PROCESS_INFORMATION) || span > remaining) {
            result.malformed = true;
            break;
        }

        if (predicate(*entry)) {
            ++result.removed;
        } else {
            BYTE* dst = writePos;
            if (dst != reinterpret_cast<BYTE*>(entry)) {
                memmove(dst, entry, span);
                auto* moved = reinterpret_cast<SYSTEM_PROCESS_INFORMATION*>(dst);
                PUCHAR name = reinterpret_cast<PUCHAR>(moved->ImageName.Buffer);
                if (name) {
                    const ULONG_PTR nameOffset =
                        reinterpret_cast<ULONG_PTR>(name) - reinterpret_cast<ULONG_PTR>(entry);
                    if (nameOffset < span) {
                        // 名字在条目内部：随条目一起左移相同的距离。
                        moved->ImageName.Buffer = reinterpret_cast<PWSTR>(dst + nameOffset);
                    } else {
                        // 名字不在条目跨度内，无法安全地跟着搬走：
                        // 清空而不是留下指向旧位置的悬空指针。
                        moved->ImageName.Buffer = nullptr;
                        moved->ImageName.Length = 0;
                        moved->ImageName.MaximumLength = 0;
                    }
                }
            }
            if (lastKept) lastKept->NextEntryOffset =
                static_cast<ULONG>(dst - reinterpret_cast<BYTE*>(lastKept));
            lastKept = reinterpret_cast<SYSTEM_PROCESS_INFORMATION*>(dst);
            writePos = dst + span;
            ++result.kept;
        }

        if (nextOffset == 0) break;
        offset += span;
    }

    if (result.kept) {
        lastKept->NextEntryOffset = 0;
        if (usedSize) *usedSize = static_cast<ULONG>(writePos - base);
    }
    return result;
}

} // namespace ProcessFilter
