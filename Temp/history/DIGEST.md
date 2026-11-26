# 历史对话导入摘要（会话 b0b985fd · 刷新区域函数分析）

- 原始文件：`Hook\b0b985fd-a1f5-4fda-bb73-791289116ef0.json`（44 条消息，id 1–18、23–48；**19–22 在文件中不存在**）
- 全文转写：`Temp\history\full.md`（含思考，7711 行）
- 对话正文：`Temp\history\dialog.md`（4386 行）
- 分段：`part1.md`（id 1–24）、`part2.md`（id 25–48）、`tail.md`（id 45–48）
- 时间：2026-11-13 21:19 ～ 2026-11-24 08:01（UTC 标注，实际本地 +08）　标题「刷新区域函数分析」，已置顶

> 说明：以下技术事实来自历史对话（IDA 伪代码 + 用户提供的机器码片段），**尚未用当前 `libTDDesk2.dll` 现场重新验证**。凡历史中标注“推断/未给出实现/需确认”的，均保留标注。

---

## 1. 背景与目标

工程 `F:\proj\JK2` 是极域（Mythware）电子教室的学生端 Hook 注入 DLL（`Hook\`）。分析对象是 `libTDDesk2.dll`（屏幕广播/实时监控）中的采屏-编码主链。

**需求主线**：把「脏矩形」的来源改掉——从原有的驱动/共享内存/回调（`sub_10021AC0` / `sub_10020710`）换成**基于自有像素缓冲 `bits` 的两帧差分**（`bits` 指针固定、内容动态更新），且尽量复用原有消费端（编码/发送）。

历史中先后推演过三条路线：① hook 绘制 API 累积脏矩形 → 否决（视频帧整帧覆盖，退化为全屏脏）；② hook 脏矩形产出函数 → 可行但覆盖不全；③ **在 `sub_100157C0` 中用 MASM 插桩 / 改 call 目标，直接把帧差结果填进 `UpdateRects`** → 最终推荐。

---

## 2. 关键数据结构（已确立）

```c
struct UpdateRects { DWORD count; RECT rects[200]; };   // sizeof = 4 + 200*16 = 0xC84 = 3204
```
三处独立吻合：`sub_100157C0` 的 `_BYTE OutBuffer[3204]`、`Src` 与 `v39` 的栈间距 `0xC84`、`sub_10020710` 的 `qmemcpy(...,0xC84u)` / `DeviceIoControl(...,0xC84u,...)`。
`sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37`：`count==0` 直接跳过编码。
工程内已有同构定义：`Hook\apidefines.h` 的 `Mythware_only::UpdateRects`。

其它结构（历史推断/部分确认）：

```c
struct RegionNode { void* next; void* prev; LONG left, top, right, bottom; };  // +0/+4/+8/+12/+16/+20（next/prev 顺序未确认）
struct FrameHeader { DWORD size; DWORD width; DWORD height; RECT rcRegion; DWORD bpp; ... }; // v8=a1+220，非标准 BITMAPINFOHEADER
```
`v5`（= `sub_100144D0` 的 `a3` / `sub_10013B40` 的 `v5`）字段（**全部为推断**）：`+0` 标志位（`&1/&2/&3`）、`+4/+8` 原点/块坐标、`+16` 格式位（`&1/&7`）、`+20` 宽、`+24` 高、`+32/+36` 偏移、`+44` 像素起点。

---

## 3. 函数职责与调用链（已确立）

| 函数 | 职责 | 关键事实 |
|---|---|---|
| `sub_100157C0` | 采集线程入口 / 主循环调度 | 4 个等待句柄 `a1+424/+428(hHandle)/+432(hEvent)` + `sub_10020930()`；超时 `a1+232`；fps `a1+212`；`a1+656` 决定主链还是旁路 `sub_10013870` |
| `sub_10021AC0` | 单矩形刷新源 | `BOOL __thiscall (const RECT* this, LPRECT dst) { return CopyRect(dst, this + 3); }`，`this+3` = `+0x30`；只复制不算 |
| `sub_10020710` | 脏矩形统一读取入口 / 三后端汇聚器 | `BOOL __cdecl(LPVOID)`，`0xC84` 输出；三后端见下 |
| `sub_1000FE30` | 数据/格式源，返回 `v16` 作 `v5` | 不是矩形；非零时 `sub_10013B40` 会额外并入 `v5` 的 `rcSrc2` |
| `sub_100144D0` | 编码/发送执行器（数据流汇聚入口） | `__userpurge @<eax>(int a1@<ecx>, void* Src, int a3, char a4)`；入口 `if (*(int*)(a1+264)>=100) return sub_100141B0(Src,a3);` |
| `sub_10013B40` | 脏矩形→区域集合→编码入口（区域汇聚） | `*(DWORD*)Src` 判空；`Src+4` 逐 RECT 与 `this+240` 求交 → `sub_10024010` 并入 `v7+620` |
| `sub_10013870` | 事件通知/提交旁路 | `a1+656 != 0` 时走；`this+660` 决定 `SetEvent(this+168)` 还是 `sub_1000FF90(this+672,this+676,1)` / 虚函数 `+16` |
| `sub_1000FF90` | 最终提交（提交汇聚） | 编码路径 `(&rcSrc,16,0)`；旁路 `(v3,v4,1)` |

**`sub_10020710` 三后端**（按全局变量互斥选择）：
1. `dword_10048580 == 0` → `DeviceIoControl(hDevice, 0x222000, 0,0, out, 0xC84, &n, 0)`（驱动）；
2. `dword_10048580 != 0 && dword_10048584 != 0` → `qmemcpy(out, lpBaseAddress, 0xC84)`（共享内存，`lpBaseAddress==0` 返回 0）；
3. `dword_10048580 != 0 && dword_10048584 == 0` → `dword_1004859C(0, out)`（回调注入）。

**四层汇聚**：控制流（`WaitForMultipleObjects` 的 `v28` 分派）→ 数据流（`sub_100144D0` 入口，4 个调用点）→ 区域（`sub_10013B40` 的 `v7+620`：`Src` 的 N 个矩形 + `v5` 的 `rcSrc2`）→ 提交（`sub_1000FF90`）。旁路 `sub_10013870` 独立于主链。

---

## 4. `sub_100157C0` 的 4 个脏矩形产生点（机器码偏移，来自用户提供的原始字节）

以函数起始为 0：

| 偏移 | 原逻辑 | 改造 |
|---|---|---|
| `0x83` | `*(DWORD*)OutBuffer=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0)` | 5 字节 `E9 rel32` → `MyInitStub`，填完跳回 `base+0x9B` |
| `0x264` | `call sub_10020710`（主路径，`OutBuffer`） | `E8 rel32` → `MyComputeDirty`（原字节 `E8 E8 AC 00 00`） |
| `0x2C4` | `call sub_10020710`（超时重试，`OutBuffer`） | `E8 rel32` → `MyComputeDirty`（原字节 `E8 74 AC 00 00`） |
| `0x369` | `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0)` | 7 字节 → `E9 rel32 + 90 90` → `MyHHandleStub`，填完跳回 `base+0x388` |

**栈换算（MASM stub 依据，历史已推算）**：
- `0x83`：入口 `esp = E`，`OutBuffer` 起点 = `E + 0x4C` → `lea eax,[esp+12+4Ch]`（stub 内已 push 3 个寄存器）；
- `0x369`：`Src` 的 count 起点 = `E + 0xCD0` → `lea eax,[esp+12+0CD0h]`（`v39` 在其 +4）；
- `0x264/0x2C4`：`call` 前已 push `OutBuffer`，故 `MyComputeDirty` 里 `[esp+4]` 就是 `UpdateRects*`。

**帧差函数契约**：`int CComputeDirtyRects(UpdateRects* out, BYTE* bits, BYTE* prev, int w, int h, int stride, int bpp, int* valid)`；比较前 `GdiFlush()`；`valid==0` 或尺寸变化 → 全屏 1 个 RECT 并重建 prev；`count` 上限 200，溢出降级全屏。

**返回值语义（反复强调）**：帧差无变化时必须 `return 1` 且 `count == 0`；**不能返回 0**，否则 `sub_100157C0` 走失败分支，触发 `v27/v18` 重试与 `sub_1000FFE0`。

**补丁实现要点**：rel32 必须运行时算 `target - (call+5)`（ASLR），`VirtualProtect` + `FlushInstructionCache`；±2GB 外需 near trampoline（`jmp dword ptr [g_p]`）。工程内已有等价设施：`Hook\helper\helper.cpp` 的 `LocalWriteMemory` / call 重定向（第 70–72 行）。

---

## 5. `__cdecl` 改 call 目标的成立条件（历史结论）

可以，但需同时满足：调用约定一致；参数个数/顺序/宽度一致（按 `[esp+4..]` 读）；返回值语义一致（`eax`）；callee-saved（ebx/esi/edi/ebp）恢复；rel32 在 ±2GB；不依赖原函数副作用；线程/重入语义一致。
不适用：`__stdcall`（callee 清栈）、`__thiscall`（ecx=this）、`__usercall/__userpurge`（如 `sub_100157C0@<eax>`、`sub_100144D0@<eax>`，参数在寄存器，必须汇编 stub）、返回结构体/浮点、SEH。

---

## 6. 输出容器矩形（最后两条问答 [45]–[48] 的结论）

- **整容器矩形**：`sub_100144D0` 中 `CopyRect((LPRECT)(v8+12), (const RECT*)(a1+240))`，`v8 = *(a1+220)`；每帧写一次，时机在 `sub_10013B40` 成功后、逐块编码前。
- **上游来源**：`a1+240` 由 `sub_10013B40` 开头 `CopyRect(v7+240, &rc1)` 更新，`rc1` 来自 **`sub_1000FF30(&rc1, &a3)`（实现未给出）**——所以“容器矩形到底是屏幕/窗口/采集区”这一点历史中始终未确认。
- **当前块矩形**：`SetRect((LPRECT)(v8+32), xLeft.left, v13+xLeft.top, xLeft.right, v22+xLeft.top+v13)`，块高由 `sub_100214C0` 经 `&Src` 输出（`v13 += Src` 累加）。
- **容器像素缓冲**：`v32 = *(v5+24)*(v30+v29)+12`；`this+640` 存指针、`this+644` 存容量（不足则 free+malloc）。
- **区域链表节点**：`a5` 节点 `i[2..5]` = `left/top/right/bottom`。
- 逐块编码前还会调 `sub_10021990` / `sub_10010670` / `sub_100107E0`（作用未知，是否改矩形未确认）。

---

## 7. 工程当前实现状态（工作区实读）

- `Hook\Hooks.cpp:295-296`：`InitPattern()` 用特征码定位两个 `call sub_10020710` 站点 → `Pattern_callsub10020710_1/_2`（**注意：两处都用 `libTDDesk2_sub_100157C0_call1` 特征，仅起点偏移 44 / 50 不同，待确认是否为笔误**）。
- `Hook\Hooks.cpp:644-652`：`Mythware_only::Hook_sub10020710(UpdateRects*)` 已存在：记 `UpdateRect = update`，调 `SetUpdateRectsToFull()`，返回 `TRUE`（**完全绕过原函数**，历史 [8] 已指出此写法丢副作用/总返回真的风险）。
- `Hook\helper\helper.cpp:82-94`：`FillDispDXGIFullRefresh()` 填 `count=1 / rects[0]={0,0,w,h}`；`SetUpdateRectsToFull()` 用 `GetDispDXGIOutSize()` 取屏幕尺寸。
- 尚未实现：帧差函数、prev 缓冲、MASM stub、`0x83/0x264/0x2C4/0x369` 四处补丁。

---

## 8. 遗留未解问题（下轮工作的输入）

1. **`sub_1000FF30(&rc1,&a3)` 实现**：`a1+240` 的真正来源（决定 `+240` 是屏幕/窗口/采集区）。
2. **`sub_100214C0` 实现**：每块高度 `Src` 与行字节数 `a1+204` 的直接计算者。
3. **`v5` 结构完整定义**（现仅推断偏移）；`v8`（`a1+220`）`+0..+11`、`+44` 起字段。
4. **`bits` 的 w/h/stride/bpp 从哪个偏移取**、`biHeight` 正负、`bits` 更新线程与采集线程是否同一线程（决定 prev 双缓冲/加锁）。
5. **`sub_10020710` 除填 `OutBuffer` 之外的副作用**（时间戳/格式/计数）——决定“直接替换”还是“先调原函数再覆盖”。
6. **`v16`（`sub_1000FE30` 返回值）传 0 是否安全**（影响 `v5` 分支与 `a3 != *(v7+256)` 格式判断）。
7. **`sub_100157C0` 的启动方式**（`CreateThread` 直接入口 vs trampoline 设 `ecx/ebp/edi`）——影响 hook 点选择。
8. **`sub_10013870` 旁路**若要支持帧差，需另建队列节点格式（未分析）。
9. `sub_10014DB0`（临界区版本）与 `sub_100144D0` 的差异；`sub_100141B0`（`a1+264>=100` 分支）是否也消费 `UpdateRects`。
10. 魔数未释义：`1179798856` / `1179798088`（`v8` 头标志）、`1129664595`、`2365400/2365348/2365440`。
