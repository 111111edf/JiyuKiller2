# 历史对话导入：刷新区域函数分析

- 会话 ID：`b0b985fd-a1f5-4fda-bb73-791289116ef0`
- 创建：2026-11-13T19:35:19.984Z　更新：2026-11-24T08:01:47.930Z
- 消息数：44　当前消息：48

### [1] USER · 2026-11-13T21:19:26.279Z · FINISHED
附件：int __usercall sub_100157C0@eax(int a1@ecx,.txt (5508B)；int __userpurge sub_100144D0@eax(int a1@ecx,.txt (4955B)

**用户：**

BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)
{
  return CopyRect(lprcDst, this + 3);
}


void __thiscall sub_10013870(int this)
{
  _DWORD *v2; // eax
  int v3; // ecx
  int v4; // eax
  int v5; // [esp-4h] [ebp-2Ch]
  int v6[5]; // [esp+14h] [ebp-14h] BYREF

  if ( *(_DWORD *)(this + 660) )
  {
    v6[1] = this + 140;
    EnterCriticalSection((LPCRITICAL_SECTION)(this + 140));
    v6[4] = 0;
    v2 = (_DWORD *)sub_10013290(0x10u, (int)v6);
    if ( v2 )
    {
      v5 = v6[0];
      *v2 = 0;
      v2[1] = 0;
      v2[2] = 0;
      v2[3] = 0;
      sub_100133F0(v2, v5);
      SetEvent(*(HANDLE *)(this + 168));
    }
    LeaveCriticalSection((LPCRITICAL_SECTION)(this + 140));
  }
  else
  {
    v3 = *(_DWORD *)(this + 672);
    if ( v3 )
    {
      v4 = *(_DWORD *)(this + 676);
      if ( v4 )
        sub_1000FF90(v3, v4, 1);
    }
    if ( *(_DWORD *)(this + 664) )
      (*(void (__thiscall **)(_DWORD))(**(_DWORD **)(this + 664) + 16))(*(_DWORD *)(this + 664));
  }
}
分析逻辑，并找出获取刷新区域的函数，如果缺少信息，请指出

---

### [2] ASSISTANT · 2026-11-13T21:19:26.274Z · FINISHED

**助手：**

## 逻辑分析

### 1. `sub_100157C0` 主循环
这是采集/编码线程的主过程，核心是等待多个事件并处理刷新/编码：

- 先 `GetThreadDesktop(GetCurrentThreadId())` 获取线程桌面，后续 `sub_1000EAB0(hObj)` 收尾。
- 从 `a1` 偏移 `+424/+428/+432` 取三个句柄，`sub_10020930()` 取第四个句柄，组成 `WaitForMultipleObjects(4, ...)` 的等待数组。
- 根据 `*(a1+656)` 分两条路径：
  - `==0`：构造 `OutBuffer[0]=1`，调用 `sub_10021AC0(&OutBuffer[4])` 获取一个 RECT 到 `OutBuffer+4`，再调用 `sub_100144D0(OutBuffer, 0)` 处理/编码。
  - `!=0`：调用 `sub_10013870(...)` 走另一条通知/提交路径。
- 用 `*(a1+212)` 计算帧间隔 `1000/fps`，用 `WaitForMultipleObjects` 超时 `*(a1+232)` 控制节拍，并做 `Sleep` 补偿。
- 句柄 `hHandle` 触发时：`ResetEvent(hHandle)`，然后根据 `a1+656` 分支：
  - 非 0：`sub_10013870(...)`
  - 为 0：`Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);`
  这里 `v39` 紧跟在 `Src` 后面，即 `Src+4`，所以构造的是 `DWORD 标志 + RECT 刷新区域` 缓冲区。
- `hEvent` 触发时：进入 `a1+324` 临界区，调用 `sub_10012480`，再 `sub_10011F80` 初始化 H264；失败输出 `"InitialThreadProc InitH264 Failed!"`。
- 超时分支：根据 `a1+436` 调 `sub_100208E0()`，否则 `sub_1000FE30(a1)` 取数据，`memset(OutBuffer,0,...)`，`sub_10020710(OutBuffer)` 获取数据；成功则按 `a1+656` 调 `sub_10014DB0` 或 `sub_100144D0`。
- 退出时若 `a1+656==0`，设置 1x1 `rc` 并调 `sub_10011990(&rc)`；最后计算并输出帧率 `*** Frame Rate: %dfps ***`。

### 2. `sub_100144D0` 编码/发送逻辑
该函数接收一个缓冲区 `Src`（首 DWORD 是标志，后跟 RECT 刷新区域），然后：

- 若 `*(a1+264) >= 100`，转 `sub_100141B0`。
- 调用 `sub_10012EF0(&v36)` 取容器/链表，`v37` 是尾节点。
- 若 `sub_10013B40(Src, a3, 0, &v36)` 成功：
  - 把 `a1+484` 的数据按 `sub_10021A10` 长度拷贝到 `a1+216`。
  - 根据 `sub_1000ECA0(a1+440)-4 <= 3` 设置图像头字段：
    - `*(WORD*)(v7+14)=24`，`*(DWORD*)(v7+16)=0`
    - `*(DWORD*)(v8+28)=24`
    - `CopyRect(v8+12, a1+240)`
  - 遍历 `v37` 链表，每个节点 `v9` 用：
    ```c
    xLeft.left   = v9[2];
    xLeft.top    = v9[3];
    xLeft.right  = v9[4];
    xLeft.bottom = v9[5];
    ```
    组成矩形，然后调用：
    ```c
    sub_10021990(&xLeft, &xLeft);
    sub_10010670(&xLeft);
    sub_100107E0(&xLeft);
    ```
    这些函数很可能对矩形做坐标转换、裁剪或合并，但实现未给出。
  - 按行 `v13` 从 0 到 `bottom-top` 编码：`sub_100214C0` 取行数据，`EncodeToJPEGBuffer`，调用虚函数发送，`SetRect(v8+32, ...)`，`sub_1000FF90` 发送。
- 最后 `sub_10012F10(v28)`。

### 3. `sub_10013870` 逻辑
它不是获取刷新区域，而是通知/提交：

- 若 `*(this+660)` 非 0：
  - 进入 `this+140` 临界区；
  - `sub_10013290(0x10, ...)` 分配 0x10 节点；
  - 初始化节点并 `sub_100133F0`；
  - `SetEvent(*(this+168))`；
  - 离开临界区。
- 否则：
  - 若 `*(this+672)` 和 `*(this+676)` 有效，调用 `sub_1000FF90(v3, v4, 1)`；
  - 若 `*(this+664)` 有效，调用其虚函数 `+16`。

## 获取刷新区域的函数

按现有代码证据，**获取刷新 RECT 的封装函数是 `sub_10021AC0`**：

```c
BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)
{
  return CopyRect(lprcDst, this + 3);
}
```

它把 `this + 3` 处的 RECT 复制到 `lprcDst`。注意 `this` 是 `RECT*`，`this + 3` 是 RECT 指针算术，偏移为 `3 * sizeof(RECT) = 0x30` 字节。因此它读取的是对象偏移 `+0x30` 的刷新矩形。

调用点也吻合：

- 初始化/事件分支：
  ```c
  *(_DWORD *)OutBuffer = 1;
  sub_10021AC0((LPRECT)&OutBuffer[4]);
  sub_100144D0(OutBuffer, 0);
  ```
  即 `OutBuffer[0]` 是标志，`OutBuffer+4` 是 `sub_10021AC0` 填出的刷新 RECT，然后整个缓冲区传给 `sub_100144D0`。

- `hHandle` 事件分支：
  ```c
  Src = 1;
  sub_10021AC0(&v39);
  sub_100144D0(&Src, 0);
  ```
  `v39` 紧跟在 `Src` 后面，即 `Src+4`，同样构成 `标志 + RECT` 缓冲区。

所以 `sub_10021AC0` 是“从内部对象取当前刷新区域并复制到输出 RECT”的函数，类似 `GetUpdateRect/GetDirtyRect` 的封装。

另外，`sub_100144D0` 内部实际编码使用的矩形来自链表节点 `v9[2..5]`，即：
```c
xLeft.left   = v9[2];
xLeft.top    = v9[3];
xLeft.right  = v9[4];
xLeft.bottom = v9[5];
```
这些节点由 `sub_10012EF0(&v36)` 和 `sub_10013B40(Src, a3, 0, &v36)` 产生。若“刷新区域”指最终待编码的矩形列表/分块，则其上游入口是 `sub_10013B40`，但该函数实现未给出，无法确认它是否就是最终业务意义上的“获取刷新区域列表”。

## 缺少信息

无法 100% 确认业务命名和完整刷新区域合并策略，缺少：

1. `a1` 结构体布局及各偏移含义：`+212/+232/+240/+264/+416/+424/+428/+432/+436/+440/+484/+656/+660/+664/+672/+676` 等。
2. `sub_10021AC0` 调用点中隐含 `ecx/this` 的来源，即它具体从哪个对象取 `this+3`。
3. `sub_10013B40`、`sub_10021990`、`sub_10010670`、`sub_100107E0`、`sub_100214C0`、`sub_10020710` 的实现；这些决定矩形如何裁剪、合并、转换。
4. `sub_10013870` 的原型与调用参数数量不一致，需确认实际调用约定。
5. 刷新区域是否经过多矩形合并，还是 `sub_10021AC0` 只返回单个 RECT。

**结论：** 现有代码中，获取刷新 RECT 的函数是 `sub_10021AC0`；`sub_100144D0` 是使用该刷新区域进行编码/发送的处理函数。若指编码循环中的脏矩形链表，则需要进一步分析 `sub_10013B40` 及其容器来源。

---

### [3] USER · 2026-11-13T21:23:22.218Z · FINISHED
附件：int __thiscall sub_10013B40(int this, char Src,.txt (9335B)

**用户：**

我们需要替换脏矩形至全屏幕，或（并）干掉得出脏矩形的‘依据’

---

### [4] ASSISTANT · 2026-11-13T21:23:22.209Z · FINISHED

**助手：**

## 结论

`sub_10013B40` 里脏矩形的**依据**有两处：

1. **`Src` 参数**：`*(DWORD*)Src` 是矩形数量，`Src+4` 起是 `RECT` 数组，循环里逐个与 `this+240` 求交后 `sub_10024010(&rcDst)` 加入区域集合。
2. **`v5`（即 `a3`）**：当 `!left && v5 && (*(BYTE*)v5 & 3) && (*(BYTE*)(v5+16) & 7)` 时，从 `v5+4/v5+8/v5+20/v5+24/v5+32/v5+36` 算出一个 `rcSrc2`，同样求交后加入区域集合。

最终区域集合 `v7+620` 经 `sub_10023F70(&rc)` 取边界，再由 `sub_10024170(a5)` 或 `sub_10012FB0` 转成 `a5` 链表，供 `sub_100144D0` 编码。所以要"替换为全屏"或"干掉依据"，最直接的修改点就在 `sub_10013B40` 的这两段。

---

## 修改方案：在 `sub_10013B40` 中忽略脏矩形，强制全屏

`this+240` 在本函数中就是裁剪边界（`IntersectRect(..., (const RECT*)(this+240), ...)`、`sub_10022D20(v7+440, (RECT*)(v7+240))`），即期望的全屏/显示区域矩形。

### 修改 1：替换 `Src` 脏矩形循环（必改）

**原代码：**
```c
LABEL_12:
  sub_10023E70(v7 + 620);
  v11 = 0;
  if ( *(_DWORD *)Src )
  {
    v12 = (const RECT *)(Src + 4);
    do
    {
      IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
      sub_10024010(&rcDst);
      ++v11;
      ++v12;
    }
    while ( v11 < *(_DWORD *)Src );
    v7 = this;
  }
```

**改为：**
```c
LABEL_12:
  sub_10023E70(v7 + 620);
  v11 = 0;
  if ( *(_DWORD *)Src )
  {
    // 忽略脏矩形列表，直接加入全屏区域
    CopyRect(&rcDst, (const RECT *)(this + 240));
    sub_10024010(&rcDst);
    v7 = this;
  }
```

效果：只要 `Src` 非空（表示有变化需要编码），区域集合里就只有全屏矩形，不再依赖 `Src+4` 的具体脏矩形。

### 修改 2：干掉 `v5` 的脏矩形依据（建议一并改）

**原代码：**
```c
  if ( !left && v5 && (*(_BYTE *)v5 & 3) != 0 && (*(_BYTE *)(v5 + 16) & 7) != 0 )
  {
    v13 = *(_DWORD *)(v5 + 8) - *(_DWORD *)(v5 + 36);
    v14 = *(_DWORD *)(v5 + 4) - *(_DWORD *)(v5 + 32) + *(_DWORD *)(v5 + 20);
    rcSrc2.left = *(_DWORD *)(v5 + 4) - *(_DWORD *)(v5 + 32);
    v15 = v13 + *(_DWORD *)(v5 + 24);
    rcSrc2.top = v13;
    rcSrc2.bottom = v15;
    rcSrc2.right = v14;
    IntersectRect(&rcDst, (const RECT *)(v7 + 240), &rcSrc2);
    sub_10024010(&rcDst);
  }
```

**改为（直接删除，或注释掉）：**
```c
  // 全屏已在上面加入，v5 的脏矩形依据不再需要
  // （若想保留也不会破坏全屏并集，但会多一次区域合并）
```

如果只是"换成全屏"，其实保留这一段也无害：`IntersectRect(全屏, rcSrc2)` 结果仍是全屏的子集，`sub_10024010` 做并集后区域仍是全屏。但想"干掉依据"，就删掉。

### 修改 3：可选——从源头 `sub_10021AC0` / `sub_10020710` 改

`sub_100157C0` 中：
```c
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);   // 填 1 个 RECT
sub_100144D0(OutBuffer, 0);
```
以及
```c
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) ) { ... sub_100144D0(OutBuffer, v16); }
```

- `sub_10021AC0` 只是 `CopyRect(lprcDst, this+3)`（偏移 0x30 的 RECT），要让它返回全屏，需要知道全屏 RECT 的位置，当前信息不足。
- `sub_10020710` 实现未给出，无法安全修改。

因此**不建议**动这两个源头；在 `sub_10013B40` 内部覆盖最安全，且 `sub_100144D0`/`sub_100157C0` 都走这一个入口。

---

## 修改后行为推演

- `sub_10023E70(v7+620)` 重置区域集合；
- `sub_10024010(&rcDst)` 加入 `this+240` 全屏；
- `sub_10023F70(&rc)` 取边界 → `rc` = 全屏；
- `sub_100219E0(&rc) >= 0x2000` 通常成立（屏幕远大于 8192 像素）→ `sub_10024170(a5)`，把区域集合转成 `a5` 链表，链表里就是全屏矩形；
- 后续遍历 `a5` 链表，`sub_10022D20(v7+440, &rcSrc)` 对全屏矩形处理；
- `sub_100144D0` 拿到 `a5` 后按全屏编码。

若屏幕极小（< 8192 像素）走 `sub_10012FB0` 插入新节点分支，插入的 `rc` 仍是全屏边界，结果一致。

---

## 缺少的信息

1. `sub_10024010`、`sub_10023F70`、`sub_10023E70`、`sub_10024170`、`sub_100219E0` 的实现——用于确认它们确实是区域并集/边界/清空/转链表/面积，以及 `sub_10024170(a5)` 是否会把区域集合完整写入 `a5` 链表。
2. `this+240` 是否严格等于"全屏"而非"窗口客户区"；若是窗口矩形，需要把 `this+240` 换成真正的屏幕 RECT（例如 `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)` 构造的 RECT）。
3. `sub_1000FF30(&rc1, &a3)` 的语义——它修改 `a3`（后续 `v5`），虽然与脏矩形无关，但影响 `v5` 分支的条件；删掉修改 2 后不再依赖它，但 `a3` 还参与尺寸比较 `a3 != *(v7+256)`，需确认不影响格式切换。
4. `a5` 链表的初始状态和 `sub_10024170` 是否清空 `a5`——若 `sub_10024170` 只是"把区域追加到 a5"，而 `a5` 之前已有旧矩形，则可能出现旧脏矩形 + 全屏并存；从代码看 `a5` 是调用方 `sub_100144D0` 传入的 `&v36` 容器，`sub_10023E70` 清的是 `v7+620` 而非 `a5`，这点需确认。

**最小可靠改法**：只做修改 1（把 `IntersectRect + 原 v12` 换成 `CopyRect + this+240`），即可保证最终区域包含全屏；修改 2、3 是"干掉依据"的彻底版，可按需采用。

---

### [5] USER · 2026-11-13T21:25:22.982Z · FINISHED

**用户：**

如果使用的是hook，又是怎么样的，需要hook什么函数

---

### [6] ASSISTANT · 2026-11-13T21:25:22.978Z · FINISHED

**助手：**

## Hook 方案总览

要在**不修改原始二进制**的前提下把脏矩形替换为全屏，核心是拦截"脏矩形被消费"的那个汇聚点。结合前面对 `sub_100157C0 → sub_100144D0 → sub_10013B40` 的分析：

| Hook 点 | 覆盖范围 | 推荐度 | 说明 |
|---|---|---|---|
| `sub_10013B40` 入口 | 所有脏矩形入口（`Src` + `a3` 两处依据） | ★★★★★ | 脏矩形最终汇聚点，改 `Src` 即可 |
| `sub_10021AC0` | 仅事件触发的刷新区域 | ★★★ | 源头之一，但覆盖不全 |
| `sub_10020710` | 轮询变化数据 | ★ | 实现未知，风险高 |
| `sub_100144D0` | 编码入口 | ★★ | `a3` 依据仍在，且不覆盖 `sub_100141B0` 分支 |
| `sub_100157C0` | 主循环 | ☆ | 太大，不必要 |

**最优选择：Hook `sub_10013B40` 入口**，在调用原函数前把 `Src` 改写为"1 个全屏 RECT"。

---

## 为什么选 `sub_10013B40`

`sub_100144D0` 里脏矩形最终只通过一个调用进入编码：

```c
if ( sub_10013B40(Src, (void *)a3, 0, (int)&v36) )
```

`sub_10013B40` 内部消费两处脏矩形依据：

1. **`Src`**：`*(DWORD*)Src` 是数量，`Src+4` 起是 `RECT` 数组，循环里 `IntersectRect(&rcDst, this+240, v12)` 后 `sub_10024010(&rcDst)` 加入区域集合。
2. **`a3`（即 `v5`）**：从 `v5+4/8/20/24/32/36` 算 `rcSrc2`，同样 `IntersectRect` 后加入集合。

只要在入口把 `Src` 改成"1 个全屏 RECT"，第一处依据就变成全屏；第二处依据产生的 `rcSrc2` 与全屏求交仍是 `rcSrc2` 子集，最终区域集合的并集仍是全屏。**所以只需改 `Src`，不必动 `a3`**，改动最小、副作用最小。

调用点缓冲区大小也安全：

- `sub_100144D0(OutBuffer, 0)`：`OutBuffer[3204]`，充足。
- `sub_100144D0(&Src, 0)`：`Src`(4) + `v39`(16) = 20 字节，`Src+4` 的 RECT 正好落在 `v39`，不越界。

---

## Hook 实现（Detours 风格）

`sub_10013B40` 是 `__thiscall`：`this` 在 `ecx`，栈参数依次 `Src`、`a3`、`left`、`a5`。用 `__fastcall` 包装可保持 `ecx` 传递：

```cpp
#include <windows.h>

typedef int (__thiscall *Fn_sub_10013B40)(
    void* thisPtr, char* Src, int a3, char* left, LONG* a5);

static Fn_sub_10013B40 Original_sub_10013B40 = nullptr;

// __fastcall: ecx = thisPtr, edx = 占位，其余与 __thiscall 栈布局一致
static int __fastcall Hook_sub_10013B40(
    void* thisPtr, void* /*edx*/, char* Src, int a3, char* left, LONG* a5)
{
    if (Src && *reinterpret_cast<DWORD*>(Src)) {
        // 强制 1 个全屏矩形
        *reinterpret_cast<DWORD*>(Src) = 1;

        RECT* r = reinterpret_cast<RECT*>(Src + 4);

        // 方案 A：用内部裁剪矩形（this+240），通常是显示/窗口区域
        *r = *reinterpret_cast<RECT*>(
                reinterpret_cast<char*>(thisPtr) + 240);

        // 方案 B：真全屏（单显示器）
        // r->left   = 0;
        // r->top    = 0;
        // r->right  = GetSystemMetrics(SM_CXSCREEN);
        // r->bottom = GetSystemMetrics(SM_CYSCREEN);

        // 方案 C：多显示器虚拟桌面
        // r->left   = GetSystemMetrics(SM_XVIRTUALSCREEN);
        // r->top    = GetSystemMetrics(SM_YVIRTUALSCREEN);
        // r->right  = r->left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
        // r->bottom = r->top  + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    }

    return Original_sub_10013B40(thisPtr, Src, a3, left, a5);
}
```

安装：

```cpp
DetourTransactionBegin();
DetourUpdateThread(GetCurrentThread());
DetourAttach(&(PVOID&)Original_sub_10013B40,
             reinterpret_cast<PVOID>(Hook_sub_10013B40));
DetourTransactionCommit();
```

### 手写 inline hook 的注意点

- 保存入口前 5 字节（或整条指令），跳板执行后跳回 `原地址+5`。
- `__thiscall` 的 `ecx` 必须原样进入 hook 再传给原函数；用 `__fastcall` 包装最简单（MSVC x86 下 `ecx`=第一参、`edx`=第二参，其余走栈，与 `__thiscall` 栈布局一致）。
- 不要在 hook 里做耗时操作（编码线程对时序敏感，`GetTickCount` 节拍逻辑在 `sub_100157C0` 里）。
- 若目标进程有反调试/CRC 校验，需处理页面权限和校验（本问题未提及）。

---

## 可选辅助 Hook：`sub_10021AC0`

如果希望连"源头"也改掉（比如某些路径不经过 `sub_10013B40`，或想减少 `sub_10013B40` 内部的额外 `IntersectRect` 开销），可再 hook `sub_10021AC0`：

```cpp
typedef BOOL (__thiscall *Fn_sub_10021AC0)(const RECT* thisPtr, LPRECT lprcDst);
static Fn_sub_10021AC0 Original_sub_10021AC0 = nullptr;

static BOOL __fastcall Hook_sub_10021AC0(
    const RECT* thisPtr, void* /*edx*/, LPRECT lprcDst)
{
    BOOL ret = Original_sub_10021AC0(thisPtr, lprcDst);
    if (lprcDst) {
        lprcDst->left   = 0;
        lprcDst->top    = 0;
        lprcDst->right  = GetSystemMetrics(SM_CXSCREEN);
        lprcDst->bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return ret;
}
```

但注意 `sub_10020710` 分支不经过 `sub_10021AC0`，所以**单独 hook 它不能全覆盖**，只能作为 `sub_10013B40` hook 的补充。

---

## 不建议的 Hook 点

- **`sub_100144D0`**：内部 `sub_10013B40(Src, a3, ...)` 的 `a3` 依据还在；虽然被全屏并集覆盖，但 `a1+264 >= 100` 时走 `sub_100141B0` 分支完全绕过，hook 它覆盖不全。且它被 `sub_100157C0` 多处调用，改参数影响面大。
- **`sub_10020710`**：实现未给出，`OutBuffer` 格式（首 DWORD 是数量还是标志？RECT 从哪开始？）不确定，改写风险高。
- **`sub_100157C0`**：主循环太大，hook 后要自己重建事件循环，不现实。

---

## 风险与需确认项

1. **`this+240` 是否等于全屏**：它在本函数里是 `IntersectRect` 的裁剪边界、`sub_10022D20(v7+440, this+240)` 的基准，很可能是显示区域/窗口客户区。若业务要求真全屏，用方案 B/C 的 `GetSystemMetrics`。
2. **`Src` 缓冲区大小**：已确认 `sub_100144D0` 的两个调用点都 ≥ 20 字节。若 `sub_10013B40` 还有其他调用者（未在给定代码中出现），需逐一确认。
3. **编码缓冲区容量**：全屏后 `sub_100144D0` 里按行 `xLeft.bottom - xLeft.top` 循环次数暴增，`a1+216/220/224` 的图像缓冲区、JPEG 输出缓冲区是否够大，需检查分配逻辑（`sub_10021A10`、`sub_1000FF90` 内部）。
4. **CPU/带宽副作用**：原来"无变化不编码"变成"有变化就全屏编码"，帧率和 CPU 会明显上升，这是替换全屏的预期代价。
5. **`sub_10013B40` 的其他调用者**：hook 是全局的，任何调用 `sub_10013B40` 的模块都会受影响。若存在只想要局部改的调用者，需在 hook 里加条件（例如按 `thisPtr` 或调用返回地址过滤）。
6. **`sub_1000FF30(&rc1, &a3)`**：在 `LABEL_12` 之前执行，会修改 `a3` 并可能触发格式切换/重建（`sub_100210B0/sub_100229A0/sub_10012480/sub_10011F80`）。它不读 `Src` 内容，hook 改 `Src` 不影响这段逻辑，但若格式切换失败返回 0，全屏也不会编码——需确认目标机器格式切换正常。
7. **`sub_10023E70(v7+620)` 的区域集合**：hook 只改 `Src`，`sub_10024010(&rcDst)` 仍会把全屏加入集合；`sub_10023F70(&rc)` 取边界得到全屏；`sub_10024170(a5)` 或 `sub_10012FB0` 转成链表。这段实现未给出，需确认 `sub_10024170` 是否清空 `a5`，避免旧脏矩形残留（不过全屏并集后仍是全屏，通常无害）。

---

## 结论

**Hook `sub_10013B40` 入口**，在 hook 里把 `Src` 改写为：

```
*(DWORD*)Src = 1;
*(RECT*)(Src+4) = 全屏 RECT;   // this+240 或 GetSystemMetrics
```

然后转调原函数。这是覆盖最全、改动最小、风险可控的方案。`sub_10021AC0` 可作为可选补充；`sub_100144D0`、`sub_10020710`、`sub_100157C0` 不建议 hook。缺少的关键信息是 `this+240` 的确切语义、`sub_10024170` 的实现、以及全屏编码后的缓冲区容量，这三点决定方案 A 还是 B/C 以及是否需要额外扩容 hook。

---

### [7] USER · 2026-11-13T21:40:45.253Z · FINISHED

**用户：**

BOOL __cdecl Hook_DispDXGIGetScreenUpdate(UINT outputIndex, DispDXGIScreenUpdate* update) {
    if (!OriginalDispDXGIGetScreenUpdate) return FALSE;
    EXTERN_GUARD;
    if (!IS_LOADED) return OriginalDispDXGIGetScreenUpdate(outputIndex, update);
    if (!update) return FALSE;
    if (!UpdateRect || UpdateRect != update) UpdateRect = update;
    SetUpdateRectToFull(outputIndex);
    return TRUE;
}
struct DispDXGIScreenUpdate { DWORD count; RECT rects[200]; };
这个函数能不能做为hook转发的目标

---

### [8] ASSISTANT · 2026-11-13T21:40:45.249Z · FINISHED

**助手：**

## 结论

**技术上可以作为 hook 转发目标，但当前写法有几个关键风险，需要先确认，否则可能无效或崩溃。**

从结构体看：

```c
struct DispDXGIScreenUpdate { DWORD count; RECT rects[200]; };
```

这与前面分析的 `sub_10013B40` 消费的 `Src` 格式完全一致：

```c
*(DWORD*)Src = count;
*(RECT*)(Src + 4) = rects[0..count-1];
```

所以 `DispDXGIGetScreenUpdate` 很可能就是脏矩形的**上游源头**（`sub_10020710` 或 `sub_10021AC0` 的底层），hook 它比 hook `sub_10013B40` 更贴近业务语义。但当前 hook 函数有以下问题。

---

## 逐项分析

### 1. 签名与调用约定（最高风险）

```c
BOOL __cdecl Hook_DispDXGIGetScreenUpdate(UINT outputIndex, DispDXGIScreenUpdate* update)
```

- 如果原始 `DispDXGIGetScreenUpdate` 是 `__cdecl`，参数是 `(UINT, DispDXGIScreenUpdate*)`，**匹配**。
- 如果原始是 `__thiscall`（`ecx` 传 `this`）、`__stdcall`，或参数类型不同（例如 `IDXGIOutput*` 而非 `UINT`），**栈会错位，进程崩溃**。
- `DispDXGIScreenUpdate` 的 `rects[200]` 意味着调用方分配了 `4 + 200*16 = 3204` 字节，这与 `sub_100157C0` 里的 `_BYTE OutBuffer[3204]` **完全吻合**。这强烈暗示 `DispDXGIGetScreenUpdate` 就是 `sub_10020710(OutBuffer)` 的底层实现，且 `OutBuffer` 就是 `DispDXGIScreenUpdate`。
- 但 `DispDXGIGetScreenUpdate` 是否就是被 `sub_10020710` 调用的那个符号，需要确认。

**缺失**：原始函数声明（调用约定、参数类型、是否有 `this`/`outputIndex` 之外的隐藏参数）。

### 2. 完全绕过原函数

```c
SetUpdateRectToFull(outputIndex);
return TRUE;
```

这里**没有调用** `OriginalDispDXGIGetScreenUpdate`。这意味着：

- 原函数如果负责初始化 `update` 的其他字段（虽然结构体只有 `count` + `rects`，但可能有 `rects` 之外的元数据，或 `count` 的语义不只是数量），会丢失。
- 原函数如果负责状态更新（如 `outputIndex` 切换时重建资源、更新内部脏矩形追踪状态），会丢失，可能导致后续 `GetScreenUpdate` 行为异常。
- 原函数如果返回 FALSE 表示"无更新"，hook 总是返回 TRUE，会把"无变化"变成"有变化"，**导致每次轮询都编码全屏**。这可能是你想要的（"替换脏矩形至全屏"），但 CPU/带宽会显著上升，需确认调用方是否依赖返回值区分有无更新。

**建议**：先调 `OriginalDispDXGIGetScreenUpdate`，再覆盖 `update` 为全屏；或至少在 hook 里保留原函数的必要副作用（若已知）。

```c
BOOL ret = OriginalDispDXGIGetScreenUpdate(outputIndex, update);
if (update) {
    SetUpdateRectToFull(outputIndex);
    ret = TRUE;  // 强制有更新
}
return ret;
```

### 3. `SetUpdateRectToFull(outputIndex)` 如何修改 `update`？

当前签名只传 `outputIndex`，不传 `update`。它能修改 `update->count` 和 `update->rects[0]` 的唯一途径是**全局 `UpdateRect` 指针**：

```c
if (!UpdateRect || UpdateRect != update) UpdateRect = update;
SetUpdateRectToFull(outputIndex);
```

这段缓存逻辑说明 `SetUpdateRectToFull` 内部很可能使用全局 `UpdateRect`。但有两个问题：

- `UpdateRect != update` 时更新，意味着同一 `outputIndex` 可能对应不同 `update` 缓冲区。如果调用方每次传不同指针（或复用但地址变化），缓存会频繁切换，且 `SetUpdateRectToFull` 修改的是"上一次缓存的那个"，可能不是本次 `update`。**正确做法是每次调用都 `UpdateRect = update`，不要条件判断**。
- `SetUpdateRectToFull` 是否真的设置 `UpdateRect->count = 1` 且 `UpdateRect->rects[0] = 全屏`？实现未给出，无法确认。如果它设置的是另一个全局结构，则 hook 无效。

**缺失**：`SetUpdateRectToFull` 的实现、`UpdateRect` 的类型和生命周期。

### 4. 覆盖范围不全

`sub_100157C0` 有两条脏矩形路径：

| 路径 | 触发 | 可能底层 |
|---|---|---|
| `sub_10020710(OutBuffer)` | 轮询/超时 | `DispDXGIGetScreenUpdate`（很可能） |
| `sub_10021AC0(&OutBuffer[4])` | `hHandle` 事件 | 不经过 `DispDXGIGetScreenUpdate`（`this+3` 的 RECT） |

如果只 hook `DispDXGIGetScreenUpdate`，**事件通知路径的脏矩形仍是局部**。而 `sub_10013B40` 是两条路径的最终汇聚点，hook 它覆盖更全。

**建议**：要么同时 hook `sub_10021AC0`（改为全屏），要么直接 hook `sub_10013B40` 入口统一覆盖。`DispDXGIGetScreenUpdate` 可作为补充，不作为唯一 hook 点。

### 5. 返回值语义

```c
if (!update) return FALSE;
...
return TRUE;
```

- `update == NULL` 返回 FALSE：合理，但原函数可能对 NULL 有不同处理（如返回所需大小、或返回 FALSE 但设置 last error）。需确认调用方是否传 NULL 来查询。
- 总是 TRUE：如上所述，强制"有更新"，每次全屏编码。

### 6. 线程安全

`UpdateRect` 是全局裸指针，`if (!UpdateRect || UpdateRect != update) UpdateRect = update;` 无同步。如果 `DispDXGIGetScreenUpdate` 被多线程调用（不同 `outputIndex` 并发），会竞态，`SetUpdateRectToFull` 可能改错缓冲区。需要 `InterlockedExchangePointer` 或每 `outputIndex` 独立缓存。

### 7. 缓冲区大小

`rects[200]`，`SetUpdateRectToFull` 设置 `count = 1` 安全。但如果它设置 `count > 200` 或遍历 `count` 个 rect 而不检查，会越界。`sub_10013B40` 里 `while (v11 < *(_DWORD*)Src)` 也依赖 `count` 正确，hook 必须保证 `count = 1`。

---

## 与 `sub_10013B40` hook 的对比

| 维度 | `DispDXGIGetScreenUpdate` | `sub_10013B40` |
|---|---|---|
| 层级 | 上游源头 | 最终汇聚点 |
| 覆盖 | 只覆盖轮询路径（若事件路径独立） | 覆盖所有脏矩形路径 |
| 语义 | 更贴近 DXGI 脏矩形 API | 内部编码入口 |
| 风险 | 绕过原函数可能丢副作用；签名未知 | 需改 `Src` 缓冲区，但格式已知 |
| 推荐 | 作为补充 | 作为主 hook 点 |

---

## 结论与建议

**可以，但当前写法不够安全。** 建议：

1. **确认原始签名**：调用约定、参数类型、是否有隐藏参数。`__cdecl` 是否正确是前提。
2. **先调原函数再覆盖**：保留原函数副作用，然后强制全屏并 `return TRUE`。
3. **修正 `UpdateRect` 缓存**：每次调用都 `UpdateRect = update`（或按 `outputIndex` 分开缓存），并加同步。
4. **确认 `SetUpdateRectToFull` 真的修改 `update`**：看其实现，确保它设置 `count = 1` 和 `rects[0] = 全屏`，且全屏矩形是 `this+240` 或 `GetSystemMetrics` 对应的区域。
5. **补充 hook 点**：若事件通知路径不走此函数，需同时 hook `sub_10021AC0`，或改在 `sub_10013B40` 入口统一处理（更保险）。
6. **接受性能代价**：每次轮询全屏编码，CPU 和带宽会上升。

**缺少的关键信息**：

- `OriginalDispDXGIGetScreenUpdate` 的原始声明（调用约定、参数）。
- `SetUpdateRectToFull` 的实现，以及 `UpdateRect` 的类型/生命周期。
- `DispDXGIGetScreenUpdate` 是否被 `sub_10020710` 调用，`sub_10021AC0` 路径是否独立。
- `DispDXGIScreenUpdate` 是否还有其他字段（`rects` 之外）被原函数填充。
- 调用方如何处理返回值 `TRUE`/`FALSE`，是否还检查 `update->count`。

---

### [9] USER · 2026-11-13T21:52:14.583Z · FINISHED

**用户：**

如果使用的是hook，又是怎么样的，需要hook什么函数
struct UpdateRects { DWORD count; RECT rects[200]; };

---

### [10] ASSISTANT · 2026-11-13T21:52:14.579Z · FINISHED

**助手：**

## 先确认结构对应关系

你给出的：

```c
struct UpdateRects { DWORD count; RECT rects[200]; };
```

正好对应 `sub_10013B40` 的 `Src`：

```c
if ( !*(_DWORD *)Src ) goto LABEL_37;          // Src->count
...
v12 = (const RECT *)(Src + 4);                 // Src->rects[0]
do {
  IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
  sub_10024010(&rcDst);
  ++v11;
  ++v12;
} while ( v11 < *(_DWORD *)Src );              // count
```

所以 `Src` 就是 `UpdateRects*`。要“替换脏矩形至全屏”或“干掉依据”，本质是让后续编码器只看到全屏矩形。

---

## 推荐 hook 点（按优先级）

### 方案 A：Hook `sub_100144D0` 入口（首选，覆盖所有路径）

**原因：** `sub_100144D0` 是所有 `UpdateRects` 的统一入口，且它内部有两条分支：

```c
if ( *(int *)(a1 + 264) >= 100 )
    return sub_100141B0(Src, (void *)a3);
...
if ( sub_10013B40(Src, (void *)a3, 0, (int)&v36) )
```

只 hook `sub_10013B40` 会漏掉 `sub_100141B0` 分支。Hook `sub_100144D0` 可以在分派前直接把 `Src` 改成全屏。

**修改内容：**

```c
UpdateRects* ur = (UpdateRects*)Src;
ur->count = 1;
ur->rects[0] = 全屏RECT;
```

全屏 RECT 建议取 `a1 + 240`，因为代码里 `a1+240` 就是显示/裁剪区域：

```c
CopyRect(v8 + 12, (const RECT *)(a1 + 240));   // sub_100144D0 内
IntersectRect(&rcDst, (const RECT *)(this + 240), v12); // sub_10013B40 内
```

若需要物理屏幕，也可用：

```c
RECT full = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
```

**Hook 函数签名注意：** `sub_100144D0` 是 `__userpurge`，`a1` 在 `ecx`，其余在栈，等价于 `__thiscall`：

```c
typedef int (__thiscall *sub_100144D0_t)(int a1, void* Src, int a3, char a4);

int __thiscall Hook_sub_100144D0(int a1, void* Src, int a3, char a4)
{
    if (Src) {
        UpdateRects* ur = (UpdateRects*)Src;
        ur->count = 1;
        ur->rects[0] = *(RECT*)(a1 + 240);   // 或 GetSystemMetrics 全屏
    }
    return original_sub_100144D0(a1, Src, a3, a4);
}
```

**效果：** 无论事件分支 `sub_10021AC0`、超时分支 `sub_10020710`，还是 `sub_100141B0`/`sub_10013B40`，拿到的都是 `{count=1, rects[0]=全屏}`。`sub_10013B40` 内 `v5` 分支即使再算一次，`IntersectRect(全屏, rcSrc2)` 仍是全屏子集，并集后还是全屏，无害。

---

### 方案 B：Hook `sub_10013B40` 入口（次选）

**适用：** 确认不会走 `a1+264 >= 100` 的 `sub_100141B0` 分支，或该分支不重要。

同样在入口把 `Src->count=1; Src->rects[0]=全屏`。`this` 在 `ecx`，全屏取 `[this+240]`。

```c
typedef int (__thiscall *sub_10013B40_t)(int this, char* Src, int a3, char* left, LONG* a5);

int __thiscall Hook_sub_10013B40(int this, char* Src, int a3, char* left, LONG* a5)
{
    if (Src) {
        UpdateRects* ur = (UpdateRects*)Src;
        ur->count = 1;
        ur->rects[0] = *(RECT*)(this + 240);
    }
    return original_sub_10013B40(this, Src, a3, left, a5);
}
```

---

### 方案 C：Hook `sub_10024010`（最简单，彻底覆盖“依据”）

`sub_10024010` 是脏矩形区域合并函数，`sub_10013B40` 中所有脏矩形最终都经它加入区域集合：

```c
IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
sub_10024010(&rcDst);          // Src 脏矩形列表
...
IntersectRect(&rcDst, (const RECT *)(v7 + 240), &rcSrc2);
sub_10024010(&rcDst);          // v5 脏矩形依据
```

Hook 它，在调用原函数前把传入的 `RECT*` 改成全屏：

```c
typedef void (*sub_10024010_t)(RECT* rc);

void Hook_sub_10024010(RECT* rc)
{
    rc->left   = 0;
    rc->top    = 0;
    rc->right  = GetSystemMetrics(SM_CXSCREEN);
    rc->bottom = GetSystemMetrics(SM_CYSCREEN);
    original_sub_10024010(rc);
}
```

**优点：** 不需要处理 `__thiscall`，不需要知道 `this`，直接干掉所有“依据”——不管上游算出什么脏矩形，加入区域集合的都是全屏。

**缺点：** 如果 `sub_10024010` 还被其他非脏矩形逻辑调用，会全局影响。建议先查交叉引用，确认只有 `sub_10013B40` 的两处调用。从当前代码看，它很可能就是脏矩形合并专用。

---

### 方案 D：分支专用 hook（精准但覆盖不全）

- **Hook `sub_10021AC0`**：事件分支 `*(DWORD*)OutBuffer=1; sub_10021AC0((LPRECT)&OutBuffer[4]);` 和 `Src=1; sub_10021AC0(&v39);`。让它把目标 RECT 写成全屏。但超时分支不经过它。
- **Hook `sub_10020710`**：超时分支 `memset(OutBuffer,0,...); if (sub_10020710(OutBuffer))`。在它返回 true 后把 `OutBuffer->count=1; rects[0]=全屏`。但事件分支不经过它。

只适合“只处理某一路径”的场景。

---

### 方案 E：Hook 最终输出 `sub_10022D20`（不推荐单独用）

`sub_10013B40` 遍历 `a5` 链表时：

```c
sub_10022D20(v7 + 440, &rcSrc);
```

Hook 它把 `rcSrc` 改成全屏，可以让编码器收全屏。但 `a5` 链表里可能有多个脏矩形，会多次调用 `sub_10022D20`，每次全屏可能导致重复编码。需要配合让 `a5` 链表只含一个全屏矩形（例如 hook `sub_10024170`）。不如方案 A/C 干净。

---

## 建议组合

- **想最小改动、覆盖所有路径：** Hook `sub_100144D0`，改 `Src` 为 `{1, 全屏}`。
- **想彻底“干掉依据”、不关心调用约定：** Hook `sub_10024010`，每次把传入 RECT 改成全屏。
- **想精准控制事件/超时分支：** 分别 Hook `sub_10021AC0` 和 `sub_10020710`。

---

## 注意事项

1. **全屏矩形来源**：优先用 `this+240` / `a1+240`，这是代码内部认定的显示/裁剪区域；若要求物理全屏，用 `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`。需确认 `+240` 是窗口客户区还是屏幕矩形。
2. **`Src` 可写性**：`sub_100144D0` 的 `Src` 来自 `sub_100157C0` 的局部 `OutBuffer` 或 `&Src`（后跟 `v39`），都是可写栈缓冲区，修改安全；调用返回后调用者会重新填充。
3. **`count` 越界**：设为 1 即可，不要超过 `200`。
4. **原 `count==0` 是否强制全屏**：如果 Hook 后无条件设 `count=1`，原本“无变化”的帧也会变全屏编码，帧率/负载会上升。若只想在原本有脏矩形时替换，可加条件：
   ```c
   if (ur->count > 0) { ur->count = 1; ur->rects[0] = full; }
   ```
5. **`sub_100141B0` 分支**：只 Hook `sub_10013B40` 时，若 `*(a1+264) >= 100` 会走 `sub_100141B0`，漏掉全屏替换。所以首选 Hook `sub_100144D0`。
6. **调用约定**：`sub_100144D0`/`sub_10013B40` 是 `__thiscall` 风格（`this` 在 `ecx`），Hook 替换函数需匹配；`sub_10024010` 看起来是普通单参数函数，最容易 Hook。

**缺少信息：** `sub_100141B0`、`sub_10024010`、`sub_10024170` 的实现未给出，无法 100% 确认 `sub_10024010` 是否只用于脏矩形合并；`a1+240` 是否严格等于全屏也需结合 `sub_1000FF30`/`sub_10021A10` 的语义确认。但按现有代码，上述 hook 点足够落地。

---

### [11] USER · 2026-11-13T22:13:23.409Z · FINISHED

**用户：**

其中哪些是上游的，哪些是下游/汇聚的？sub_100144D0做了什么？其它函数做了什么

---

### [12] ASSISTANT · 2026-11-13T22:13:23.405Z · FINISHED

**助手：**

# 一、整体数据流分层

```
【上游：产生脏矩形/帧数据】
  sub_10021AC0        读对象+0x30 的 1 个 RECT（事件分支）
  sub_10020710        填 UpdateRects（超时分支）
  sub_1000FE30        取待编码数据（超时分支）
  sub_1000FF30        取源尺寸/格式（sub_10013B40 内）
  v5(a3) 字段         携带帧格式/尺寸信息
        │
        ▼
【汇聚层：统一入口 + 脏矩形→区域集合→矩形链表】
  sub_100144D0        统一分派入口（所有 UpdateRects 都进这里）
      ├─ a1+264>=100 → sub_100141B0（另一条下游路径）
      └─ sub_10013B40
            ├─ sub_10023E70     清空区域集合
            ├─ sub_10024010     矩形并入区域集合（汇聚点）
            ├─ sub_10023F70     取区域集合边界
            ├─ sub_100219E0     算面积
            ├─ sub_10024170     区域集合→a5 链表
            └─ sub_10012FB0     链表插入（小面积分支）
        │
        ▼
【下游：消费矩形、编码、发送、显示过滤器】
  sub_10021990 / sub_10010670 / sub_100107E0   矩形坐标调整
  sub_100214C0        按行取数据
  EncodeToJPEGBuffer  JPEG 编码
  虚函数 +52          编码/发送
  sub_1000FF90        发送（网络/管道）
  sub_10022D20        显示过滤器更新（消费区域）
  sub_10023A60/23C60  数据/清理
```

`sub_10013870` 不属于这条脏矩形主链，它是 `a1+656 != 0` 时的**通知/提交**路径。

---

# 二、上游（产生脏矩形/数据）

| 函数 | 角色 | 依据 |
|---|---|---|
| `sub_10021AC0` | 产出**单个 RECT**：`CopyRect(lprcDst, this+3)`，即读对象偏移 `+0x30` 的矩形 | `sub_100157C0` 中 `*(DWORD*)OutBuffer=1; sub_10021AC0(&OutBuffer[4]);` 和 `Src=1; sub_10021AC0(&v39);` |
| `sub_10020710` | 填 `OutBuffer`（即 `UpdateRects`），返回是否成功 | `memset(OutBuffer,0,...); if (sub_10020710(OutBuffer))` |
| `sub_1000FE30` | 从 `a1` 取待编码帧数据 | `v16 = sub_1000FE30(a1);` 然后传给 `sub_100144D0(OutBuffer, v16)` |
| `sub_1000FF30` | 取源矩形/格式到 `rc1`，并改写 `a3`（后续 `v5`） | `if (!sub_1000FF30(&rc1, &a3)) return 0;` |
| `v5`（`a3`） | 帧格式/尺寸结构，`+4/+8` 宽高、`+16` 格式位、`+20/+24` 行/列、`+32/+36` 偏移、`+44` 数据 | `sub_10013B40` 内大量 `*(v5+...)` |

这些是“依据”的来源。要“干掉依据”，可以在 `sub_10021AC0`/`sub_10020710` 出口改，或在更下游的汇聚点覆盖。

---

# 三、汇聚层

## 1. `sub_100144D0`：统一分派入口（最关键汇聚点）

它是 `sub_100157C0` 所有 `UpdateRects` 的唯一消费入口，做三件事：**分派 → 脏矩形转链表 → 逐矩形编码发送**。

逐步：

1. **阈值分派**
   ```c
   if (*(int*)(a1+264) >= 100)
       return sub_100141B0(Src, (void*)a3);
   ```
   编码队列积压（`a1+264`）≥100 时走另一条路径，不再走下面的 `sub_10013B40`。

2. **取容器**
   ```c
   v37 = sub_10012EF0(&v36);   // 取链表尾/容器
   ```

3. **脏矩形 → 矩形链表**
   ```c
   if (sub_10013B40(Src, (void*)a3, 0, (int)&v36)) { ... }
   ```
   `Src` 就是 `UpdateRects*`，`sub_10013B40` 把其中的脏矩形求交、合并、转成 `v36` 容器里的矩形链表，并在需要时处理分辨率/格式变化、数据格式转换。

4. **拷贝原始帧**
   ```c
   v6 = sub_10021A10(*(DWORD*)(a1+484));
   memcpy(*(void**)(a1+216), *(const void**)(a1+484), v6);
   ```
   `a1+484` 是源帧，`a1+216` 是编码输入缓冲。

5. **设置图像头（格式 4..7 时）**
   ```c
   if ((unsigned)(sub_1000ECA0(a1+440) - 4) <= 3) {
       *(WORD*)(v7+14) = 24;  *(DWORD*)(v7+16) = 0;
       v8 = *(DWORD*)(a1+220);          // 输出包缓冲
       *(DWORD*)(v8+28) = 24;
       CopyRect((LPRECT)(v8+12), (const RECT*)(a1+240));  // 全屏/显示区域
   }
   ```
   `a1+240` 在这里再次作为显示区域被写入包头。

6. **遍历矩形链表，逐矩形编码/发送**
   ```c
   for (i = *v37; i != v37; i = *i) {
       xLeft.left = v9[2]; xLeft.top = v9[3];
       xLeft.right = v9[4]; xLeft.bottom = v9[5];
       sub_10021990(&xLeft, &xLeft);   // 矩形坐标调整
       sub_10010670(&xLeft);           // 进一步处理（对齐/裁剪？）
       sub_100107E0(&xLeft);           // 进一步处理
       for (v13 = 0; v13 < bottom-top; v13 += Src) {
           sub_100214C0(&xLeft, a1+216+40, ..., v13, &Src, a1+204); // 取行
           memcpy(a1+220+52, a1+216, 0x28);                         // 包头
           if (EncodeToJPEGBuffer(...) == 0) {
               // 虚函数+52：JPEG 路径
               *(DWORD*)v8 = 1179798856; *(DWORD*)(v8+4) = a3+52;
           } else {
               // 虚函数+52：原始路径
               *(DWORD*)v8 = 1179798088; *(DWORD*)(v8+4) = a3+92;
           }
           SetRect(v8+32, xLeft.left, v13+xLeft.top, xLeft.right, Src+xLeft.top+v13);
           sub_1000FF90(*(DWORD*)(a1+220), *(DWORD*)(v8+4), 0);     // 发送
       }
   }
   ```
   统计累加到 `a1+268/272/276/280`。

7. **释放**
   ```c
   return sub_10012F10(v28);
   ```

**结论：`sub_100144D0` 是“统一入口 + 脏矩形转链表 + 逐矩形编码发送”的汇聚函数。** 它本身不产生脏矩形，只消费 `UpdateRects`。

## 2. `sub_10013B40`：脏矩形 → 区域集合 → 矩形链表（内部汇聚）

它是 `sub_100144D0` 的核心子过程，也直接接收 `UpdateRects*`。

1. `*(DWORD*)Src == 0` 直接跳 `LABEL_37`（无脏矩形）。
2. `sub_1000FF30(&rc1, &a3)` 取源尺寸/格式。
3. 分辨率/格式变化检测：`!EqualRect(&rc1, this+240) || a3 != *(this+256)` 时重置、`CopyRect(this+240, &rc1)`、更新 `this+256`，并按 `left` 分支初始化 H264 或拷贝帧；`a3<=8` 返回 0。
4. **`LABEL_12`：清空区域集合**
   ```c
   sub_10023E70(v7+620);
   ```
5. **遍历 `Src->rects[]`，逐个求交并入区域集合**
   ```c
   v12 = (const RECT*)(Src+4);
   do {
       IntersectRect(&rcDst, (const RECT*)(this+240), v12);
       sub_10024010(&rcDst);          // 汇聚点
       ++v11; ++v12;
   } while (v11 < *(DWORD*)Src);
   ```
6. **`v5` 的脏矩形依据**：条件满足时从 `v5+4/+8/+20/+24/+32/+36` 算 `rcSrc2`，同样 `IntersectRect + sub_10024010` 并入。
7. **取区域集合边界**
   ```c
   sub_10023F70(&rc);
   ```
8. **区域集合 → `a5` 链表**
   ```c
   if (sub_100219E0(&rc) >= 0x2000)
       sub_10024170(a5);              // 大面积：整体转链表
   else
       sub_10012FB0(...);             // 小面积：插入单节点
   ```
9. **更新显示过滤器**
   ```c
   sub_10022260(v7+440); sub_10021A40(v7+440); GdiFlush();
   for (i = *v16[1]; i != v16[1]; i = *i) {
       // i[2..5] → rcSrc
       sub_10022D20(v7+440, &rcSrc);  // 每个矩形更新显示过滤器
   }
   GdiFlush(); v6 = 1;
   ```
10. **`LABEL_37`：处理 `v5` 帧数据**
    根据 `v5+0` 格式位、`v5+16` 位，做 RGBA/BGR 行拷贝或位图掩码转换到 `this+640` 缓冲，调用 `sub_10023A60(v34)`、`sub_10023C60(...)`，最后临界区内 `sub_1000FF90(&rcSrc, 16, 0)` 发送。

**结论：`sub_10013B40` 是脏矩形“依据”的最终汇聚处**：`Src->rects` 和 `v5` 两条依据都在这里经 `sub_10024010` 并入区域集合，再转 `a5` 链表交给 `sub_100144D0` 编码。

## 3. 汇聚层内部函数职责

| 函数 | 职责（按调用上下文推断） |
|---|---|
| `sub_10023E70(v7+620)` | 清空区域集合 |
| `sub_10024010(&rcDst)` | **把矩形并入区域集合（并集/合并）**，所有脏矩形依据的汇聚点 |
| `sub_10023F70(&rc)` | 取区域集合的**总边界矩形** |
| `sub_100219E0(&rc)` | 算矩形**面积**（与 `0x2000` 比较） |
| `sub_10024170(a5)` | 区域集合 → `a5` 矩形**链表**（大面积分支） |
| `sub_10012FB0(...)` | 链表**插入新节点**（小面积分支） |
| `sub_10012EF0(&v36)` | 取容器/链表尾 |
| `sub_10012F10(v28)` | 释放容器 |
| `sub_10021990(&xLeft,&xLeft)` | 矩形坐标调整（可能坐标变换/对齐） |
| `sub_10010670 / sub_100107E0` | 矩形进一步处理（对齐/裁剪/扩展，需实现确认） |
| `sub_100214C0(...)` | 按行 `v13` 从编码缓冲取一行数据 |
| `sub_10022260 / sub_10021A40(v7+440)` | 显示过滤器准备/提交 |
| `sub_10022D20(v7+440,&rcSrc)` | **显示过滤器更新**，消费每个矩形 |

---

# 四、下游（编码/发送/显示）

| 函数 | 职责 |
|---|---|
| `EncodeToJPEGBuffer` | JPEG 编码，返回 0 走 JPEG 路径，否则走原始路径 |
| 虚函数 `+52` | 编码/打包发送（两个分支分别用 `a1+220+52`、`a1+220+92` 包头） |
| `sub_1000FF90` | **最终发送**（网络/管道/共享内存），`sub_10013B40` 和 `sub_10013870` 都调用它 |
| `SetRect(v8+32, ...)` | 设置发送包中的矩形字段 |
| `sub_10023A60 / sub_10023C60` | 帧数据后处理/清理 |
| `sub_100141B0` | `a1+264>=100` 时的另一条下游路径（实现未给） |

---

# 五、`sub_10013870` 的定位

不属于脏矩形主链，是 `a1+656 != 0` 时的**通知/提交**：

- `this+660` 非 0：临界区 `this+140`，`sub_10013290(0x10)` 分配节点，`sub_100133F0` 初始化，`SetEvent(this+168)` 通知。
- 否则：`sub_1000FF90(this+672, this+676, 1)` 发送；`this+664` 虚函数 `+16` 提交。

它不产生也不消费 `UpdateRects`，只是把“有变化”这一事件通知出去。

---

# 六、Hook 选点与上下游关系

| Hook 点 | 层次 | 覆盖范围 | 说明 |
|---|---|---|---|
| `sub_10021AC0` / `sub_10020710` | 上游 | 仅事件/超时各自分支 | 改“依据”的源头，但需分别处理两条路径 |
| `sub_100144D0` | **汇聚入口** | 所有 `UpdateRects`（除 `a1+264>=100` 走 `sub_100141B0`） | 首选，直接改 `Src->count/rects[0]` |
| `sub_10013B40` | 汇聚内部 | 仅 `sub_100144D0` 正常分支 | 次选，漏 `sub_100141B0` |
| `sub_10024010` | **最终汇聚点** | `Src->rects` 和 `v5` 两条依据都经过 | 最彻底“干掉依据”，需确认无其他调用者 |
| `sub_10022D20` | 下游 | 每个矩形更新显示过滤器 | 不适合单独做全屏，会多次全屏 |

**“上游/下游”结论：**
- 上游 = `sub_10021AC0`、`sub_10020710`、`sub_1000FE30`、`sub_1000FF30`、`v5` 字段。
- 汇聚 = `sub_100144D0`（入口）→ `sub_10013B40`（转链表）→ `sub_10024010`（矩形并集，最终汇聚点）→ `sub_10023F70`/`sub_10024170`（边界/链表）。
- 下游 = `sub_10021990`/`sub_10010670`/`sub_100107E0`（矩形调整）、`sub_100214C0`（取行）、`EncodeToJPEGBuffer`/虚函数+52（编码）、`sub_1000FF90`（发送）、`sub_10022D20`（显示过滤器）。

---

# 七、缺少信息

1. `sub_10024010` 的交叉引用——确认是否只用于脏矩形合并，才能安全 hook 它。
2. `sub_10023F70`/`sub_10024170`/`sub_100219E0`/`sub_10023E70` 实现——确认区域集合语义（并集/边界/面积/清空）。
3. `sub_10010670`/`sub_100107E0`/`sub_10021990` 实现——确认矩形调整是否会改变全屏矩形。
4. `sub_100141B0` 实现——`a1+264>=100` 分支是否也消费 `UpdateRects`。
5. `a1+240` 是否严格等于全屏/显示区域，还是窗口客户区。
6. `sub_1000FF90` 的协议语义——它是最终发送，改它风险最高，不建议。

---

### [13] USER · 2026-11-13T22:16:31.777Z · FINISHED

**用户：**

这一次不直接搞矩形的依据，而是更改依据来源，如果使用的是hook，又是怎么样的，需要hook什么函数
struct UpdateRects { DWORD count; RECT rects[200]; };

---

### [14] ASSISTANT · 2026-11-13T22:16:31.764Z · FINISHED

> 🔍 搜索：Windows 脏矩形 捕获 Hook 函数 BitBlt GetUpdateRect | GetUpdateRect hook 脏矩形 全屏 修改 | DwmGetWindowAttribute hook 脏矩形 来源 | 桌面复制 API 脏矩形 回调 hook

> 🔍 搜索：Hook GetUpdateRect 全屏 脏矩形 | Hook GetUpdateRgn 脏矩形 | Hook BitBlt 脏矩形 捕获 | IDXGIOutputDuplication GetFrameDirtyRects hook | Hook sub_10020710 脏矩形

**助手：**

基于你提供的代码逻辑，如果要通过Hook来替换脏矩形来源，核心思路是拦截**最终生成脏矩形数据**的函数，并将其返回值篡改为全屏矩形。你给出的 `UpdateRects` 结构体是典型的自定义数据格式，关键是要找到哪个函数负责填充它。

### 🎯 脏矩形的可能来源与Hook优先级

代码中的 `sub_10013B40` 处理两种脏矩形数据：一种是 `Src` 参数指向的 **`(count, RECT数组)`** 结构，另一种是 `v5` 参数中的坐标计算。结合你的 `UpdateRects` 结构体，脏矩形的产生很可能来自以下几个层面的API调用。

| Hook优先级 | 候选函数 | 所属模块 | 理由与拦截效果 |
| :--- | :--- | :--- | :--- |
| **最高** | **`sub_10020710`** | 程序内部（自定义） | 这是 `sub_100157C0` 中**直接填充 `OutBuffer`** 的函数，`OutBuffer` 随后被送入 `sub_100144D0`。它极可能就是构建 `UpdateRects` 的内部函数。Hook它，可以直接将 `OutBuffer` 的内容改写为 `{count=1, rects[0]=全屏}`。 |
| **高** | **`BitBlt` / `StretchBlt`** | `gdi32.dll` | 如果是GDI渲染路径，所有屏幕更新最终都通过 `BitBlt` 完成。Hook它可以捕获每一次 blit 的源矩形，并将其直接修改为全屏区域。这是截屏和远程桌面类程序常用的干扰/捕获点。 |
| **高** | **`GetFrameDirtyRects`** | `dxgi.dll` | 如果程序使用**Desktop Duplication API**（Win8+高效截屏方式），脏矩形直接来源于此。Hook该函数，可以强制其返回的全屏矩形作为唯一的脏区。这是目前最“源头”的拦截方式。 |
| **中** | **`GetUpdateRect` / `GetUpdateRgn`** | `user32.dll` | 这是传统的窗口失效区域获取函数。Hook它们可以将窗口的无效区强制设为全屏。但需注意，如果程序直接使用DXGI或GDI blit，可能根本不会调用这两个函数。 |
| **低** | `UpdateWindow` 或 `InvalidateRect` | `user32.dll` | 这是更上游的函数，通过强制触发全屏重绘来间接产生全屏脏矩形，但副作用较大，可能引入不必要的性能开销。 |

### 🛠️ 具体Hook实施要点（以 `UpdateRects` 为例）

无论Hook上述哪个函数，最终目标都是将输出篡改为你定义的 `UpdateRects` 格式。

**1. 对于内部函数 `sub_10020710` 的Hook**
这是最直接的路径。你需要定位该函数在内存中的地址，并用Detours、MinHook等库进行拦截。

```c
// 假设 sub_10020710 的原型为 BOOL __stdcall sub_10020710(void* OutBuffer)
typedef BOOL (__stdcall *pfnSub10020710)(void* OutBuffer);
pfnSub10020710 Original_sub_10020710 = (pfnSub10020710)0x10020710; // 示例地址

BOOL __stdcall Hooked_sub_10020710(void* OutBuffer) {
    // 1. (可选) 先调用原函数，让程序完成内部状态更新
    BOOL bRet = Original_sub_10020710(OutBuffer);
    
    // 2. 无论原函数返回什么，都强制覆盖为全屏UpdateRects
    if (bRet) { // 或直接无条件覆盖
        UpdateRects* pRects = (UpdateRects*)OutBuffer;
        pRects->count = 1;
        pRects->rects[0].left   = 0;
        pRects->rects[0].top    = 0;
        // 需要获取真实的屏幕宽高，这里假设为1920x1080
        pRects->rects[0].right  = GetSystemMetrics(SM_CXSCREEN); 
        pRects->rects[0].bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return bRet; // 或 return TRUE;
}
```
**关键点**：你的 `UpdateRects` 结构体与 `sub_10013B40` 期望的 `Src` 参数布局完全一致（`count` + `RECT[]`），因此直接覆盖 `OutBuffer` 即可生效。

**2. 对于 `BitBlt` 或 `GetFrameDirtyRects` 的Hook**
如果Hook这些系统API，你需要将拦截到的矩形信息“翻译”成程序期望的 `UpdateRects` 格式。以 `BitBlt` 为例：

```c
// 在 Hook 函数中，你可以篡改传入的源矩形参数
BOOL WINAPI Hooked_BitBlt(
    HDC hdcDest, int x, int y, int width, int height,
    HDC hdcSrc, int sx, int sy, DWORD rop)
{
    // 核心思想：将源矩形(sx, sy, width, height)强制改为全屏
    // 但更常见的做法是“记录”这次blit，并通知你的采集线程
    
    // 方案A：直接修改blit区域为全屏（副作用大，可能导致画面异常）
    // sx = 0; sy = 0; width = GetSystemMetrics(SM_CXSCREEN); height = GetSystemMetrics(SM_CYSCREEN);
    
    // 方案B（推荐）：记录脏矩形，保持原blit不变
    // 将 (sx, sy, width, height) 转换并存储到你的全局 UpdateRects 变量中
    // 你的采集线程（如 sub_100157C0）后续从这个全局变量读取脏矩形
    
    return Original_BitBlt(hdcDest, x, y, width, height, hdcSrc, sx, sy, rop);
}
```
对于 `GetFrameDirtyRects`，原理类似，你需要Hook其返回的 `pDirtyRectsBuffer`，将其中的 `RECT` 数组覆盖为全屏矩形，并将 `DirtyRectsBufferSizeRequired` 设置为 `sizeof(RECT)`。

### ⚠️ 关键注意事项

1. **屏幕尺寸获取**：构造全屏 `RECT` 时，应使用 `GetSystemMetrics(SM_CXSCREEN)` 和 `SM_CYSCREEN`，而非固定值，以适配多显示器或分辨率变化。
2. **线程安全**：如果采用“记录-读取”模型（方案B），全局的 `UpdateRects` 变量需要加锁（如 `CriticalSection`）保护，因为Hook回调（在绘制线程）和采集线程（`sub_100157C0`）可能并发访问。
3. **`v5` 路径的处理**：`sub_10013B40` 中 `v5` 路径的脏矩形计算逻辑**不经过** `Src` 参数。如果你的程序确实走了这个分支，Hook `sub_10020710` 可能无法覆盖它。此时，**Hook `GetUpdateRect` 或上游的 `InvalidateRect`** 是更全面的选择，因为它会同时影响 `Src` 和 `v5` 两条路径的原始数据来源。
4. **Hook时机**：对于程序内部函数（如 `sub_10020710`），需要在程序加载后、主循环开始前完成Hook（如在DLL注入的 `DllMain` 中或通过APC注入）。对于系统API，在进程初始化早期进行Hook最为可靠。

### 💎 总结

要彻底更改脏矩形来源，**最优路径是Hook程序内部的 `sub_10020710`**，直接将输出覆盖为 `UpdateRects{1, 全屏}`。若此路不通（例如该分支未被使用），则根据渲染方式选择Hook **`BitBlt`**（GDI路径）或 **`GetFrameDirtyRects`**（DXGI Desktop Duplication路径）。传统的 `GetUpdateRect` 可作为备选，以覆盖基于窗口消息的刷新路径。

---

### [15] USER · 2026-11-13T22:20:03.319Z · FINISHED

**用户：**

这一次不直接搞矩形的依据，不改成全屏，而是计算事先准备好的内存dc的脏矩形，该内存dc绑定了由CreateDIBSection创建的图像，如果使用的是hook，又是怎么样的，需要hook什么函数
struct UpdateRects { DWORD count; RECT rects[200]; };

---

### [16] ASSISTANT · 2026-11-13T22:20:03.315Z · FINISHED

> 🔍 搜索：GDI脏矩形 获取 GetUpdateRect GetClipBox 内存DC | CreateDIBSection dirty rect tracking hook BitBlt StretchBlt | GDI hook 脏矩形 InvalidateRect UpdateWindow BeginPaint | GetClipBox 内存DC 返回 无效 矩形

> 🌐 打开：https://www.cnblogs.com/bandaoyu/p/16752971.html

> 🌐 打开：https://topic.alibabacloud.com/tc/a/using-getupdaterect-and-getclipbox_8_8_32042248.html

> 🌐 打开：https://cloud.tencent.cn/developer/ask/sof/102016169?from=16139#1

> 🔍 搜索：GDI 脏矩形 跟踪 hook BitBlt 内存DC CreateDIBSection | GetUpdateRect 内存DC 脏矩形 | CreateDIBSection 脏矩形 跟踪 hook | GetClipBox 脏矩形 内存DC | UpdateRects 结构体 脏矩形 GDI hook

**助手：**

你这次的需求是：**不修改脏矩形的生成依据，也不直接改成全屏，而是针对一块由 `CreateDIBSection` 创建的、绑定了特定内存 DC 的图像，去跟踪它自身累积的脏矩形**。并且想知道如果用 Hook，应该挂哪些函数。

---

### 为什么不能用 `GetUpdateRect` / `GetClipBox` 直接拿内存 DC 的脏矩形

`GetUpdateRect` 和 `GetUpdateRgn` 是 **窗口系统** 的更新区域机制，它们只对 `HWND` 有效，并且依赖 `InvalidateRect` / `InvalidateRgn` 来累积“无效区域”。当调用 `BeginPaint` 后，系统记录的更新区域会被 reset。

对于 `CreateCompatibleDC` 或 `CreateDIBSection` 绑定的**内存 DC**，GDI 并不为你维护一个“脏矩形”列表。`GetClipBox` 虽然能返回 DC 当前的裁剪区域，但它返回的是**裁剪边界**，不是“自上次清空以来被绘制过的区域”。而且 Wine 的提交记录也显示，`GetClipBox` 对 non-memory DC 和 memory DC 的语义是分开处理的，不能假设内存 DC 的 `GetClipBox` 会反映脏区。

因此，内存 DC 的脏矩形**必须由你自己在绘制发生时累积**。`UpdateRects` 结构体就是用来做这件事的。

---

### 自建脏矩形累积的核心：`UpdateRects`

```c
struct UpdateRects {
    DWORD count;
    RECT rects[200];
};
```

你需要维护一个与目标内存 DC（或 DIB Section）关联的 `UpdateRects` 实例。每当有绘制操作**落在该 DC 上**时，就把对应的矩形（必要时与已有矩形合并或裁剪）追加进去。

如果走 **Hook 路线**，核心思路是：**截获所有会修改该内存 DC 像素的 GDI 调用，在调用成功后把被修改的区域记入 `UpdateRects`**。

---

### 需要 Hook 的函数（按重要性排序）

#### 1. `BitBlt` / `StretchBlt` / `StretchDIBits` / `TransparentBlt` / `PlgBlt`

这是**最关键的 Hook 点**。内存 DC 的像素通常通过 blit 操作被写入或从别处拷贝进来。NVDA 的 GDI 钩子中就专门 hook 了 `BitBlt`，用来判断内容是从哪个 DC 拷到哪个 DC。

Hook 逻辑：
- 判断 `hdcDest` 是否是你关心的那个内存 DC（或其关联的 DIB Section 对应的 DC）。
- 如果是，目标矩形就是 `(xDest, yDest, xDest + nWidth, yDest + nHeight)`（`StretchBlt` 同样按目标宽高计算）。
- 注意裁剪：如果 DC 当前有裁剪区域，实际脏区是目标矩形与裁剪区域的交集。

`StretchDIBits` 和 `SetDIBitsToDevice` 是直接从 DIB 像素数据画到 DC 的函数，同样需要处理，目标矩形参数与 `BitBlt` 类似。

#### 2. 基本图元绘制函数

如果内存 DC 上不仅有 blit，还有直接的 GDI 绘制，需要 hook 这些：

| 函数 | 脏矩形来源 |
|---|---|
| `FillRect` / `FillRgn` | 传入的 RECT / HRGN |
| `Rectangle` / `Ellipse` / `RoundRect` | 边界矩形（或包围盒） |
| `TextOut` / `ExtTextOut` / `DrawText` | 通常用 `GetTextExtentPoint32` 估算，或保守用 `rc` 参数（`ExtTextOut` 有 `lpRect`） |
| `LineTo` / `Polyline` / `Polygon` | 各点坐标的包围盒（需考虑 pen 宽度） |
| `SetPixel` / `SetPixelV` | 单个像素（效率极低，通常不建议作为主要脏区来源） |
| `AlphaBlend` / `GradientFill` | 目标矩形 |

对于 `TextOut` 这类没有显式矩形参数的函数，保守做法是把**整个 DC 区域**标记为脏，或者根据字体度量估算一个包围盒。如果想精确，需要 hook `GetTextExtentPoint32` 来辅助计算，但这会增加复杂度。

#### 3. `CreateDIBSection` + `SelectObject`（用于识别目标 DC）

你无法凭空知道哪个 `HDC` 对应你关心的 DIB Section。需要：

- Hook `CreateDIBSection`：记录返回的 `HBITMAP` 和 `ppvBits` 指针，建立关联。
- Hook `CreateCompatibleDC` / `CreateDC`：记录新创建的 DC。
- Hook `SelectObject`：当一个 `HBITMAP`（来自 `CreateDIBSection`）被选入某个 `HDC` 时，建立 `HDC ↔ DIB Section` 的映射。NVDA 的钩子同样 hook 了 `SelectObject` 来跟踪 DC 与位图的关系。

之后，在 `BitBlt` 等绘制钩子中，通过 `HDC` 反查它当前是否绑定了你的目标 DIB Section，来决定是否记录脏区。

> 注意：`CreateDIBSection` 本身可能不通过用户态的 `VirtualAlloc` 分配内存，直接 hook 内存分配函数是抓不到它的。必须 hook GDI API 本身。

#### 4. `GdiFlush`（可选，用于同步边界）

`GdiFlush` 在远程桌面抓屏中常被用来确保 GDI 命令批处理完成，使 DIB Section 的像素数据就绪。如果你的脏矩形消费端依赖“绘制完成”的时机，可以在 `GdiFlush` 之后统一处理本批累积的 `UpdateRects`。但它本身不产生脏矩形，不是必须 hook 的。

---

### 推荐 Hook 组合（最小可靠集）

```
CreateDIBSection      → 识别目标位图
CreateCompatibleDC    → 识别内存 DC
SelectObject          → 建立 HDC ↔ DIB 映射
BitBlt                → 主要脏区来源
StretchBlt            → 缩放脏区来源
StretchDIBits         → DIB 直接绘制
FillRect              → 填充脏区
Rectangle             → 矩形绘制脏区
```

在此基础上，根据目标 DC 实际使用的绘制函数，逐步补充 `TextOut`/`ExtTextOut`/`AlphaBlend` 等。

---

### 脏矩形累积伪代码（配合 `UpdateRects`）

```c
// 全局或线程局部
UpdateRects g_dirty;
CRITICAL_SECTION g_dirtyCs;

void AddDirtyRect(const RECT *prc) {
    if (!prc || IsRectEmpty(prc)) return;
    EnterCriticalSection(&g_dirtyCs);
    if (g_dirty.count < 200) {
        g_dirty.rects[g_dirty.count++] = *prc;
    } else {
        // 满了：与最后一个合并，或强制标记全屏
        UnionRect(&g_dirty.rects[199], &g_dirty.rects[199], prc);
    }
    LeaveCriticalSection(&g_dirtyCs);
}

// BitBlt hook 示例
BOOL WINAPI Hook_BitBlt(HDC hdcDest, int x, int y, int cx, int cy,
                        HDC hdcSrc, int x1, int y1, DWORD rop) {
    BOOL ret = Real_BitBlt(hdcDest, x, y, cx, cy, hdcSrc, x1, y1, rop);
    if (ret && IsTargetDC(hdcDest)) {
        RECT rc = { x, y, x + cx, y + cy };
        // 可选：与 DC 的裁剪区域求交
        AddDirtyRect(&rc);
    }
    return ret;
}
```

消费端（你的编码线程）在合适的时机取走 `g_dirty` 并 reset：

```c
void ConsumeDirty(UpdateRects *out) {
    EnterCriticalSection(&g_dirtyCs);
    *out = g_dirty;
    g_dirty.count = 0;
    LeaveCriticalSection(&g_dirtyCs);
}
```

---

### 缺少的信息

1. **目标内存 DC 上具体有哪些绘制操作**：代码片段中只看到 `sub_1000FF90` 等函数，不知道它内部用的是 `BitBlt`、`StretchDIBits` 还是其他 GDI 调用。Hook 列表需要根据实际绘制路径裁剪。
2. **目标 DIB Section 的 `HBITMAP` 和 `HDC` 从哪里来**：需要先在目标进程中找到 `CreateDIBSection` 返回的句柄，才能建立 `IsTargetDC` 判断。
3. **`UpdateRects.rects[200]` 溢出时的策略**：是合并、丢弃，还是降级为全屏标记，取决于你的画质/性能容忍度。
4. **脏矩形消费端期望的坐标系**：是 DIB 的像素坐标，还是窗口客户区坐标，决定 Hook 时是否需要做坐标转换。
5. **是否已有现成的 GDI 拦截框架**（如 Detours/Microsoft Detours、MinHook、NVDA 的 gdiHooks 思路），会影响 Hook 的实现细节。

---

### [17] USER · 2026-11-13T22:22:40.878Z · FINISHED

**用户：**

目标dc是一个动态视频帧，需要改成计算2帧之间脏矩形

---

### [18] ASSISTANT · 2026-11-13T22:22:40.875Z · FINISHED

**助手：**

## 先澄清一个关键点

你要的是**帧间差分**，这跟前面讨论的“Hook GDI 绘制 API 累积脏矩形”是两条完全不同的路：

| 方案 | 脏矩形来源 | 是否需要 Hook 绘制 API |
|---|---|---|
| 绘制累积 | 每次 `BitBlt`/`FillRect` 的目标矩形 | **需要** Hook 所有写 DC 的 GDI 函数 |
| 帧间差分 | 前后两帧像素比较 | **不需要** Hook 绘制 API，只需要知道“帧缓冲区地址”和“新帧就绪时机” |

对动态视频帧（DIB Section 每帧被整体覆盖）来说，**绘制累积方案会退化为“整帧都脏”**，因为解码器通常 `BitBlt`/`StretchDIBits` 整帧。所以帧间差分才是正确方向：它能把“整帧重画但大部分像素没变”的情况压回真实变化区域。

---

## 一、帧间差分方案（推荐，不依赖 Hook 绘制）

### 1. 数据结构对齐

你给的 `UpdateRects` 结构，和前面代码里的缓冲区布局完全一致：

```c
struct UpdateRects { DWORD count; RECT rects[200]; };
```

- `sub_100157C0` 里：`*(DWORD*)OutBuffer = 1; sub_10021AC0(&OutBuffer[4]);` → `count=1`，RECT 从 `+4` 开始。
- `sub_10013B40` 里：`*(DWORD*)Src` 是数量，`Src+4` 起是 RECT 数组。

所以差分结果直接填进这个结构，就能无缝交给原有的 `sub_100144D0` → `sub_10013B40` 编码路径，**不需要动脏矩形下游逻辑**。

### 2. 双缓冲前提

帧间差分必须有“上一帧”的像素。取决于 DIB Section 的更新方式：

- **解码器双/三缓冲**：能拿到两个缓冲区指针，直接比较，零拷贝。
- **单缓冲被覆盖**：必须在解码器写入前（或每帧编码后）`memcpy` 一份 prev。1080p 32bpp 约 8MB，`memcpy` 约 1ms，可接受，但要注意时机——必须在下一帧写入前完成拷贝。

### 3. 差分 + 合并算法

推荐**分块比较 + 行段合并**，兼顾速度和 `rects[200]` 上限：

```c
#define TILE_W 32
#define TILE_H 8
#define MAX_RECTS 200
#define FULLSCREEN_RATIO 0.5   // 脏面积超过 50% 直接返回全屏

// 返回 1 表示有变化
int ComputeFrameDirty(const BYTE* prev, const BYTE* cur,
                      int width, int height, int stride, int bpp,
                      UpdateRects* out)
{
    out->count = 0;
    int total_dirty = 0;
    int bytes_per_pixel = bpp / 8;

    // 逐 tile 比较，生成脏 tile 位图
    static BYTE tileDirty[1024][1024]; // 按需动态分配
    int tilesX = (width  + TILE_W - 1) / TILE_W;
    int tilesY = (height + TILE_H - 1) / TILE_H;

    for (int ty = 0; ty < tilesY; ty++) {
        for (int tx = 0; tx < tilesX; tx++) {
            int x0 = tx * TILE_W, y0 = ty * TILE_H;
            int x1 = min(x0 + TILE_W, width);
            int y1 = min(y0 + TILE_H, height);
            int dirty = 0;

            for (int y = y0; y < y1 && !dirty; y++) {
                const BYTE* p = prev + y * stride + x0 * bytes_per_pixel;
                const BYTE* q = cur  + y * stride + x0 * bytes_per_pixel;
                size_t n = (x1 - x0) * bytes_per_pixel;
                // 32bpp 时可用 SIMD 只比 RGB，忽略 alpha：
                if (bpp == 32) {
                    for (size_t i = 0; i < n; i += 16) {
                        __m128i a = _mm_loadu_si128((__m128i*)(p + i));
                        __m128i b = _mm_loadu_si128((__m128i*)(q + i));
                        __m128i eq = _mm_cmpeq_epi32(a, b); // 整 32 位比较
                        if (_mm_movemask_epi8(eq) != 0xFFFF) { dirty = 1; break; }
                    }
                } else {
                    if (memcmp(p, q, n) != 0) dirty = 1;
                }
            }
            tileDirty[ty][tx] = (BYTE)dirty;
            if (dirty) total_dirty += (x1 - x0) * (y1 - y0);
        }
    }

    if (total_dirty == 0) return 0;

    // 脏面积过大，直接全屏，避免碎片化
    if (total_dirty > width * height * FULLSCREEN_RATIO) {
        out->count = 1;
        out->rects[0] = (RECT){ 0, 0, width, height };
        return 1;
    }

    // 合并脏 tile 为矩形：贪心扫描
    // 简化版：逐行找连续脏 tile 段，再垂直合并相同 x 范围的段
    // 具体实现见下
    MergeTilesToRects(tileDirty, tilesX, tilesY, width, height, out);
    return 1;
}
```

`MergeTilesToRects` 的简化策略：

1. 逐行扫描 `tileDirty`，把连续的脏 tile 合成一个“行段” `{tx0, tx1, ty}`。
2. 维护“活动矩形”列表：如果当前行段与上一个行段在 x 范围上重叠且行号连续，就向下扩展该矩形；否则新开一个矩形。
3. 矩形数达到 `MAX_RECTS` 时，把剩余脏区域合并进最后一个矩形或触发全屏。

这样输出的 `out->rects` 都是 tile 对齐的，可以直接交给 `sub_100144D0`。下游 `sub_10013B40` 会再与 `this+240` 求交、裁剪，不影响正确性。

### 4. 接入前文代码的位置

`sub_100157C0` 主循环里，两个入口都需要替换：

**入口 A：`hHandle` 事件分支**
```c
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
```
改为：
```c
UpdateRects ur;
if (ComputeFrameDirty(prevBits, curBits, w, h, stride, 32, &ur)) {
    sub_100144D0(&ur, 0);   // 直接用差分结果
}
// 拷贝 cur -> prev（若单缓冲）
```

**入口 B：超时分支**
```c
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) ) {
    ...
    sub_100144D0(OutBuffer, v16);
}
```
改为：跳过 `sub_10020710`，用 `ComputeFrameDirty` 填 `OutBuffer`，再判断 `count` 是否为 0 决定是否编码。

这样 `sub_10013B40` 收到的 `Src` 就是差分矩形列表，原来的“脏矩形依据”（`Src+4` 的 RECT 数组）被替换为差分结果，但**下游编码/裁剪逻辑完全复用**。

---

## 二、如果坚持用 Hook，需要 Hook 什么

帧间差分本身**不需要 Hook 绘制 API**。Hook 只用来解决两个问题：**拿到帧缓冲区地址** 和 **知道新帧就绪时机**。

### 1. Hook `CreateDIBSection` —— 拿缓冲区

```c
HBITMAP WINAPI Hook_CreateDIBSection(HDC hdc, const BITMAPINFO* pbmi,
                                     UINT usage, void** ppvBits,
                                     HANDLE hSection, DWORD offset)
{
    HBITMAP hbm = Real_CreateDIBSection(hdc, pbmi, usage, ppvBits, hSection, offset);
    if (hbm) {
        // 记录：hbm -> { *ppvBits, pbmi->bmiHeader.biWidth/biHeight/biBitCount }
        RegisterTargetDib(hbm, *ppvBits, pbmi);
    }
    return hbm;
}
```

`biHeight` 为负表示 top-down DIB，stride 计算要对应。差分时 `RECT.top/bottom` 的语义必须与该 DIB 的坐标系一致。

> `CreateDIBSection` 的内存不一定走用户态 `VirtualAlloc`，所以 hook 内存分配函数抓不到；必须 hook GDI API 本身。

### 2. Hook `SelectObject` —— 关联 DC 与位图

```c
HGDIOBJ WINAPI Hook_SelectObject(HDC hdc, HGDIOBJ h)
{
    HGDIOBJ old = Real_SelectObject(hdc, h);
    if (IsTargetDib(h)) {
        // 记录 hdc -> hbm 的当前绑定
        BindDcToDib(hdc, h);
    }
    return old;
}
```

### 3. Hook `BitBlt` / `StretchDIBits` / `GdiFlush` —— 帧就绪信号

这些 Hook **不用于累积脏矩形**，只用于在“新帧写完后”设置一个标志，让编码线程去做差分：

```c
BOOL WINAPI Hook_BitBlt(HDC hdcDest, int x, int y, int cx, int cy,
                        HDC hdcSrc, int x1, int y1, DWORD rop)
{
    BOOL ret = Real_BitBlt(hdcDest, x, y, cx, cy, hdcSrc, x1, y1, rop);
    if (ret && IsTargetDc(hdcDest)) {
        // 标记“新帧已写入”，触发差分；也可以在这里直接做差分
        SetEvent(g_frameReadyEvent);
        // 注意：若单缓冲，要在下一次写入前先保存 prev
    }
    return ret;
}
```

如果解码器不经过 `BitBlt`，而是直接写 `ppvBits`，那 Hook `BitBlt` 就抓不到。此时需要：

- Hook 解码库的输出函数（FFmpeg `av_image_copy`、DirectShow 的 `Receive`、D3D 的 `Map`/`Unmap` 等），或者
- 放弃 Hook，直接用主循环里已有的事件（`WaitForMultipleObjects` 返回说明上游已发信号）作为“帧就绪”时机。

### 4. Hook 清单总结

| 目的 | Hook 函数 | 是否必须 |
|---|---|---|
| 拿 DIB 缓冲区指针和尺寸 | `CreateDIBSection` | 是 |
| 关联 HDC ↔ DIB | `SelectObject` / `CreateCompatibleDC` | 是 |
| 新帧就绪信号（blit 路径） | `BitBlt` / `StretchBlt` / `StretchDIBits` | 视解码器路径 |
| 新帧就绪信号（GDI 批处理边界） | `GdiFlush` | 可选 |
| 新帧就绪信号（非 GDI 路径） | 解码库输出函数 | 视情况 |
| 累积脏矩形 | `FillRect`/`TextOut`/... | **不需要**（帧间差分不用） |

**关键结论：帧间差分方案下，Hook 的作用从“采集脏矩形”降级为“定位缓冲区和时机”，工作量小很多，而且不依赖具体绘制函数，兼容性更好。**

---

## 三、性能与工程注意点

1. **比较宽度**：32bpp 时若 alpha 通道无意义，SIMD 比较可按 32 位整字比较（如上 `_mm_cmpeq_epi32`），Alpha 变化也算脏；若想忽略 Alpha，需 `_mm_and_si128` 掩掉高 8 位。
2. **stride 对齐**：`stride = ((width * bpp + 31) / 32) * 4`，不能简单用 `width * 4`。
3. **单缓冲的 prev 拷贝时机**：必须在下一帧写入 `ppvBits` **之前**完成 `memcpy(prev, cur, size)`，否则 prev 会被覆盖。双缓冲则只需交换指针。
4. **`rects[200]` 溢出**：用“脏面积 > 50% 直接全屏”兜底，避免矩形碎片化导致编码开销反而变大。
5. **坐标系**：差分得到的 RECT 是 DIB 像素坐标；`sub_10013B40` 会与 `this+240` 求交，需确认 `this+240` 与 DIB 尺寸/原点一致（若 DIB 是 bottom-up，可能要翻转 y）。
6. **线程安全**：差分结果写入 `UpdateRects` 时，若编码线程和写入线程不同，需要临界区或双缓冲交换，避免读到半更新状态。

---

## 四、缺少的信息

1. **DIB Section 的更新方式**：是解码器 `BitBlt` 到 DC，还是直接写 `ppvBits`？决定 Hook 点是 `BitBlt` 还是解码库输出。
2. **单缓冲还是多缓冲**：决定是否需要 `memcpy` prev，以及拷贝时机。
3. **`biBitCount` 和 `biHeight` 符号**：决定 stride 和 y 方向，影响 RECT 坐标。
4. **`sub_10020710` 的实现**：如果它本来就是帧间差分（名字像“获取更新”），可能只需改内部比较逻辑而不是替换调用点。
5. **`this+240` 的语义**：是屏幕矩形还是窗口客户区，决定差分结果是否要平移/缩放。
6. **`UpdateRects.rects[200]` 的既有合并策略**：下游是否假设矩形无重叠、按某种顺序排列，差分输出需遵守。

**最短路径建议**：先不 Hook，直接在 `sub_100157C0` 的两个 `sub_100144D0` 调用点前插入 `ComputeFrameDirty`，用 DIB 的 `ppvBits` 和尺寸做差分，填 `UpdateRects` 后走原编码路径。验证效果后，若发现“帧就绪时机”不可靠，再补 Hook `BitBlt`/`GdiFlush` 来精确触发。

---

### [23] USER · 2026-11-13T22:25:26.282Z · FINISHED

**用户：**

目标dc是一个动态视频帧，需要改成计算2帧之间的脏矩形，除了hook，还可以调用函数，修改代码

---

### [24] ASSISTANT · 2026-11-13T22:25:26.276Z · FINISHED

**助手：**

## 总体思路：用帧差法生成 `UpdateRects`

既然目标是“一块由 `CreateDIBSection` 创建、绑定到内存 DC 的动态视频帧”，而且允许改代码/调函数，最直接的做法不是去 Hook 绘制 API，而是：

1. 保留一份**上一帧像素副本**（prev buffer）。
2. 每帧数据就绪后，把当前 DIB 像素与 prev 做比较，得到差异区域，填入 `UpdateRects`。
3. 用这个 `UpdateRects` 替换原来由 `sub_10021AC0` / `sub_10020710` 产出的脏矩形，再交给 `sub_100144D0`。
4. 比较完后把当前帧拷到 prev。

`UpdateRects` 的布局（`count` + `RECT[]`）恰好就是 `sub_10013B40` 期望的 `Src` 格式：`*(DWORD*)Src` 是数量，`Src+4` 起是 `RECT` 数组。所以可以直接把 `&ur` 当 `Src` 传给 `sub_100144D0`，无需改 `sub_10013B40` 的矩形解析逻辑。

---

## 1. 先确认 DIB 像素布局

从 `sub_100144D0` 可以反推出输入 DIB 的格式：

- `v7 = *(a1+216)` 指向一个 `BITMAPINFOHEADER`（40 字节）：
  ```c
  *(WORD*)(v7+14) = 24;   // biBitCount
  *(DWORD*)(v7+16) = 0;   // biCompression = BI_RGB
  ```
- `sub_100214C0` 用 `*(a1+216) + 40` 作为像素起始，说明像素紧跟 40 字节头，无调色板。
- `v8 = *(a1+220)` 是输出 DIB 头，`*(DWORD*)(v8+28) = 24` 可能对应 `biSizeImage` 或类似字段。

因此对 `a1+484`（源 DIB）也有理由认为：

```
像素起始 = *(BYTE**)(a1+484) + sizeof(BITMAPINFOHEADER)   // +40
bpp      = *(DWORD*)(a1+256)   // 或 a3，代码里 a3 <= 8 直接 return 0
width    = 从 BITMAPINFOHEADER.biWidth 读，或 a1+240 的 right-left
height   = 从 BITMAPINFOHEADER.biHeight 读，或 a1+240 的 bottom-top
stride   = ((width * bpp + 31) & ~31) / 8
```

> 需要确认 `a1+484` 是否就是 DIB Section 的 `ppvBits` 所在结构，以及 `biHeight` 正负（自下而上/自上而下）。若不确定，优先用 `BITMAPINFOHEADER` 字段，并处理 `biHeight < 0` 的情况。

---

## 2. 帧差比较函数

建议分块比较（块大小 16×16 或 32×32），块级差异再合并成矩形，控制 `UpdateRects` 不超过 200 个。

```c
#define BLOCK 16

static BOOL BlockDiff(const BYTE* cur, const BYTE* prev,
                      int stride, int bpp, int bw, int bh)
{
    for (int y = 0; y < bh; y++) {
        if (memcmp(cur + y * stride, prev + y * stride, (size_t)bw * bpp) != 0)
            return TRUE;
    }
    return FALSE;
}

void ComputeFrameDiffRects(
    const BYTE* curBits,   // 当前帧像素起始
    const BYTE* prevBits,  // 上一帧像素副本
    int width, int height, int stride, int bpp,
    struct UpdateRects* out)
{
    out->count = 0;

    int bx = (width  + BLOCK - 1) / BLOCK;
    int by = (height + BLOCK - 1) / BLOCK;

    // 块级差异标记，用位图或 byte 数组
    BYTE* mask = (BYTE*)calloc((size_t)bx * by, 1);
    int diffBlocks = 0;

    for (int y = 0; y < by; y++) {
        int y0 = y * BLOCK;
        int bh = min(BLOCK, height - y0);
        for (int x = 0; x < bx; x++) {
            int x0 = x * BLOCK;
            int bw = min(BLOCK, width - x0);
            const BYTE* c = curBits  + (size_t)y0 * stride + (size_t)x0 * bpp;
            const BYTE* p = prevBits + (size_t)y0 * stride + (size_t)x0 * bpp;
            if (BlockDiff(c, p, stride, bpp, bw, bh)) {
                mask[y * bx + x] = 1;
                diffBlocks++;
            }
        }
    }

    // 差异过多或面积过大：直接返回全屏一个矩形，避免矩形爆炸
    if (diffBlocks == 0) { free(mask); return; }
    if (diffBlocks > (bx * by) / 2) {
        RECT full = { 0, 0, width, height };
        out->rects[out->count++] = full;
        free(mask);
        return;
    }

    // 简单贪心合并：逐行把连续块合并成行段，再把相邻行段合并成矩形
    // 这里给出“逐行段 → 矩形”的简化版
    for (int y = 0; y < by; y++) {
        int x = 0;
        while (x < bx) {
            if (!mask[y * bx + x]) { x++; continue; }
            int xStart = x;
            while (x < bx && mask[y * bx + x]) x++;
            // 尝试向下合并相同 x 范围的连续行
            int yEnd = y + 1;
            while (yEnd < by) {
                BOOL same = TRUE;
                for (int xx = xStart; xx < x; xx++) {
                    if (!mask[yEnd * bx + xx]) { same = FALSE; break; }
                }
                if (!same) break;
                yEnd++;
            }
            // 记录矩形
            if (out->count < 200) {
                RECT r;
                r.left   = xStart * BLOCK;
                r.top    = y * BLOCK;
                r.right  = min(x * BLOCK, width);
                r.bottom = min(yEnd * BLOCK, height);
                out->rects[out->count++] = r;
            } else {
                // 溢出降级为全屏
                RECT full = { 0, 0, width, height };
                out->count = 1;
                out->rects[0] = full;
                free(mask);
                return;
            }
            // 清除已合并的行段，避免重复
            for (int yy = y; yy < yEnd; yy++)
                for (int xx = xStart; xx < x; xx++)
                    mask[yy * bx + xx] = 0;
        }
    }
    free(mask);
}
```

**性能**：1080p RGB24，块比较 16×16，最多约 8160 块；每块 `memcmp` 很小，整体开销可控。若追求更快，可对整行 `memcmp`，不同再细化到块/像素。

**溢出策略**：`count >= 200` 时降级为全屏一个矩形，保证不越界，同时避免 200 个碎片矩形导致编码端开销过大。

---

## 3. 代码修改点（推荐：改 `sub_100157C0`，不动 `sub_10013B40`）

### 3.1 增加 prev 缓冲与状态

在 `a1` 结构体外部或内部增加：

```c
struct FrameDiffState {
    BYTE*  prevBits;
    int    width, height, stride, bpp;
    BOOL   valid;
};
```

首次比较时按当前 `width/height/stride` 分配；分辨率变化时 `realloc` 并 `valid = FALSE`（视为全屏差异）。

### 3.2 替换 `sub_100157C0` 中的脏矩形来源

原代码有三处产生 `OutBuffer` 脏矩形：

**(a) 初始化分支**
```c
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);
sub_100144D0(OutBuffer, 0);
```

**(b) `hHandle` 事件分支**
```c
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
```

**(c) 超时/数据分支**
```c
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) ) {
    if ( *(_DWORD *)(a1 + 656) )
        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
    else
        sub_100144D0(OutBuffer, v16);
    ...
}
```

统一改成先做帧差，再传 `&ur`：

```c
// 在 sub_100157C0 内，任何准备调用 sub_100144D0 / sub_10014DB0 之前：
struct UpdateRects ur = {0};
const BYTE* curBits = (const BYTE*)(*(DWORD*)(a1 + 484) + 40); // 像素起始，需按实际头大小
int w = ..., h = ..., stride = ..., bpp = ...;                  // 从 BITMAPINFOHEADER 或 a1+240/a1+256 取

GdiFlush();  // 确保绘制完成，避免读到半帧

if (!g_fd.valid || g_fd.width != w || g_fd.height != h || g_fd.stride != stride) {
    // 尺寸变化：全屏
    ur.count = 1;
    ur.rects[0] = (RECT){0, 0, w, h};
    // 重新分配 prev
    ...
    g_fd.valid = TRUE;
} else {
    ComputeFrameDiffRects(curBits, g_fd.prevBits, w, h, stride, bpp, &ur);
}
// 拷贝当前帧到 prev
memcpy(g_fd.prevBits, curBits, (size_t)stride * h);

// 用 ur 替换原来的 OutBuffer/Src
if ( *(_DWORD *)(a1 + 656) )
    sub_10014DB0((LPCRITICAL_SECTION)&ur, v16);
else
    sub_100144D0((int)&ur, v16);   // ur 布局 = count + RECT[]，与 Src 一致
```

注意：
- `sub_100144D0` 的第一个参数是 `int a1@ecx`，但实际调用时 `Src` 是第二个参数。根据调用 `sub_100144D0(OutBuffer, 0)`，`OutBuffer` 是 Src，`0` 是 v5。所以传 `&ur` 作为 Src 即可。
- `v16` 是 `sub_1000FE30(a1)` 的返回值，可能携带编码格式信息。**若只想用帧差结果，应让 `v16` 为 0 或让 `sub_10013B40` 忽略 `v5` 的脏矩形分支**，否则 `v5` 还会额外 `IntersectRect` 加入矩形（虽然通常是子集，但可能扩大区域）。最干净的做法：调用时传 `0`，或在 `sub_10013B40` 中把 `v5` 条件分支禁用。
- 若 `ur.count == 0`，`sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37` 会直接返回 `v6=0`，即**跳过整帧编码**，这是帧差法的额外收益（静态画面不编码）。

### 3.3 为什么不用改 `sub_10013B40`

`sub_10013B40` 的 `Src` 只做两件事：
1. `*(DWORD*)Src` 判断有无脏矩形；
2. `(RECT*)(Src+4)` 逐个与 `this+240` 求交后加入区域集合。

`UpdateRects` 的 `count + rects[]` 完全满足这个格式。所以外部替换 `Src` 即可，`sub_10013B40` 内部逻辑不变。

---

## 4. Hook 方案：如果不想改 `sub_100157C0`

可以 Hook 帧完成点，在 Hook 中执行帧差，把结果写入一个全局 `UpdateRects`，再让原逻辑读取。需要 Hook 的函数：

| Hook 点 | 作用 |
|---|---|
| `sub_1000FF90` | 帧数据提交/发送函数，`sub_10013B40` 末尾也调用它。Hook 它可在帧写入完成后触发比较。 |
| `BitBlt` / `StretchBlt` / `StretchDIBits` | 若视频帧是通过 GDI blit 写入 DIB Section，Hook 目标矩形可作为“帧更新”触发点。 |
| `sub_10020710` | 原脏矩形来源之一，Hook 它可直接替换其输出为帧差结果。 |
| `sub_10021AC0` | 原刷新 RECT 来源，Hook 它返回全屏或帧差矩形。 |
| `sub_10013B40` | 在入口处把 `Src` 替换为全局 `UpdateRects`，最集中。 |
| `GdiFlush` | 可选，用于确认帧绘制批次完成，保证比较时像素稳定。 |
| `CreateDIBSection` / `SelectObject` | 若需从外部识别目标 DIB 和 DC，用它们建立映射。 |

**Hook 帧差的典型流程**：

```c
// Hook sub_1000FF90 或 BitBlt
BOOL WINAPI Hook_SubmitFrame(...) {
    BOOL ret = Real_SubmitFrame(...);
    if (ret && IsTargetFrame(...)) {
        GdiFlush();
        struct UpdateRects ur;
        ComputeFrameDiffRects(curBits, g_prev, w, h, stride, bpp, &ur);
        memcpy(g_prev, curBits, stride * h);
        EnterCriticalSection(&g_cs);
        g_pending = ur;          // 供采集线程取用
        g_hasPending = TRUE;
        LeaveCriticalSection(&g_cs);
    }
    return ret;
}

// Hook sub_10020710 或 sub_10021AC0，返回 g_pending
```

Hook 方案的缺点：需要处理线程同步（绘制线程 vs 采集线程）、`g_pending` 的生命周期、以及 Hook 点是否覆盖所有帧写入路径。**改 `sub_100157C0` 更简单、更可控**，因为采集线程本身就是串行处理帧的。

---

## 5. 关键注意点

1. **`GdiFlush()` 必须在比较前调用**：`sub_10013B40` 内部已有 `GdiFlush`，说明 GDI 绘制是批处理异步的，直接读 DIB 可能读到旧/半帧数据。
2. **`biHeight` 符号**：若 `biHeight < 0`，像素自上而下，stride 逻辑不变但行序相反；比较时逐行 memcmp 仍然有效，但矩形坐标需按实际布局换算。
3. **分辨率/格式变化**：`a3 != *(v7+256)` 分支会重建 DIB，此时 prev 必须失效并全屏标记。
4. **`UpdateRects` 200 上限**：块合并策略要保证不越界；溢出降级全屏是安全选择。
5. **`v5` 参数**：若 `sub_100144D0` 的 `v5` 非 0，`sub_10013B40` 会额外加入 `v5` 描述的矩形。要纯净帧差，应传 0 或禁用该分支。
6. **零差异跳过编码**：`ur.count == 0` 时 `sub_10013B40` 返回 0，`sub_100144D0` 不会编码。若上层需要“心跳帧”，需额外处理。

---

## 6. 缺少的信息

1. `a1+484` 的确切结构：是 `BITMAPINFOHEADER + 像素` 还是仅像素指针？头大小是否恒为 40？有无调色板？
2. `a1+256`、`a1+204`、`a1+240` 的语义：`a1+256` 是否就是 bpp？`a1+240` 是否就是当前帧矩形？
3. `sub_1000FE30(a1)` 返回的 `v16` 内容：它是否携带编码格式/帧类型，传 0 是否安全。
4. 帧完成的精确时机：`sub_1000FF90` 是否是最后一笔写入？是否存在多个 blit 分块写入同一帧？
5. `sub_10014DB0` 与 `sub_100144D0` 的差异：前者似乎是临界区版本，替换 `Src` 时两者都要适配。
6. 是否允许多线程同时访问 DIB：若解码/绘制线程与 `sub_100157C0` 采集线程不同，prev 拷贝和比较需要同步或双缓冲。

**最小可靠改法**：在 `sub_100157C0` 每次调用 `sub_100144D0` / `sub_10014DB0` 前，用 `ComputeFrameDiffRects` 生成 `UpdateRects`，直接作为 `Src` 传入，`v5` 传 0；prev 缓冲按分辨率变化重建。这样既不改 `sub_10013B40` 的矩形依据，也不改成全屏，完全基于内存 DC 的帧间差异。

---

### [25] USER · 2026-11-13T23:03:03.597Z · FINISHED
附件：int __usercall sub_100157C0@eax(int a1@ecx,.txt (5508B)

**用户：**

目前有一像素数据指针bits，该像素数据是动态更新的，改 sub_100157C0 时，需通过该像素数据计算脏矩形
1)需要更改函数的哪个部分？
2)能否复用部分/全部原先脏矩形相关的函数

---

### [26] ASSISTANT · 2026-11-13T23:03:03.593Z · INCOMPLETE

---

### [27] USER · 2026-11-13T23:03:26.924Z · FINISHED
附件：int __usercall sub_100157C0@eax(int a1@ecx,.txt (5508B)

**用户：**

目前有一像素数据指针bits，指针不变，该像素数据是动态更新的，改 sub_100157C0 时，需通过该像素数据计算脏矩形
1)需要更改函数的哪个部分？
2)能否复用部分/全部原先脏矩形相关的函数

---

### [28] ASSISTANT · 2026-11-13T23:03:26.918Z · FINISHED

**助手：**

## 1) 需要更改 `sub_100157C0` 的哪些部分

`sub_100157C0` 里产生脏矩形并送入编码的共有 **三处**，都是把“`count + RECT[]`”格式的缓冲区传给 `sub_100144D0` / `sub_10014DB0`：

### (a) 初始化分支
```c
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);
sub_100144D0(OutBuffer, 0);
```
→ 首帧没有 `prev`，改为帧差函数输出“全屏 1 个 RECT”，或保留原样（取决于 `bits` 对应区域是否等于 `sub_10021AC0` 返回的 RECT）。

### (b) `hHandle` 事件分支
```c
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
```
→ 改为帧差结果写入 `&Src`。注意栈布局：`Src` 在 `[ebp-CD8h]`，`v39` 在 `[ebp-CD4h]`，`OutputString` 在 `[ebp-54h]`，两者之间正好 `0xC84 = 3204` 字节，**`&Src` 本身就是一块完整的 `UpdateRects` 缓冲区**，可以安全填充。

### (c) 主循环超时/数据分支
```c
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) )
{
    if ( *(_DWORD *)(a1 + 656) )
        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
    else
        sub_100144D0(OutBuffer, v16);
    ...
}
```
→ 把 `sub_10020710(OutBuffer)` 替换为帧差函数输出到 `OutBuffer`。`OutBuffer` 是 `_BYTE[3204]`，**大小正好等于 `sizeof(UpdateRects) = 4 + 200*16 = 3204`**，格式完全一致。

### 另外需要增加的
- **帧差状态**：`prev` 缓冲、宽/高/stride/bpp、`valid` 标志（可放在 `a1` 扩展或文件级静态）。
- **辅助函数**：`ComputeDirtyRects(void* pOut, BYTE* bits, int w, int h, int stride, int bpp)`，内部：
  1. 若 `!valid` 或尺寸变化 → `count=1, rect={0,0,w,h}`；
  2. 否则分块/逐行比较 `bits` 与 `prev`，合并成矩形填入 `UpdateRects`；
  3. `count==0` 表示无变化；
  4. 比较后 `memcpy(prev, bits, stride*h)`。
- **比较前 `GdiFlush()`**：`sub_10013B40` 内部已有 `GdiFlush`，说明 GDI 写入是批处理异步的，帧差前必须 flush，否则读到半帧。
- **`bits` 的宽/高/stride/bpp 来源**：从 `BITMAPINFOHEADER` 或 `a1` 的对应偏移取，注意 `biHeight` 符号。

> 如果 `a1+656 != 0` 的 `sub_10013870` 路径也要帧差，需要另行处理；它不走 `OutBuffer`，而是走事件队列。

---

## 2) 能否复用原先脏矩形相关的函数

**可以大量复用，核心思路是“只换脏矩形来源，不动消费端”**。

| 函数 | 是否复用 | 说明 |
|---|---|---|
| `sub_100144D0` | ✅ 完全复用 | 第二个参数 `Src` 就是 `count + RECT[]`，帧差输出的 `UpdateRects` 直接传入，无需改。 |
| `sub_10014DB0` | ✅ 完全复用 | 同上，临界区版本，格式一致。 |
| `sub_10013B40` | ✅ 完全复用 | 开头 `*(DWORD*)Src` 判空，`Src+4` 起逐 RECT 与 `this+240` 求交后 `sub_10024010` 并入区域集合。帧差矩形会自动被裁剪到显示区域，正是想要的。 |
| `sub_10023E70` / `sub_10024010` / `sub_10023F70` / `sub_100219E0` / `sub_10024170` | ✅ 间接复用 | 这些在 `sub_10013B40` 内部被调用，帧差结果传入后它们继续做区域并集/边界/转链表，逻辑不变。 |
| `OutBuffer[3204]` | ✅ 复用 | 大小恰好等于 `UpdateRects`，直接作为帧差输出缓冲。 |
| `Src` + `v39` 的栈区域 | ✅ 复用 | 同样恰好 3204 字节，`&Src` 可当 `UpdateRects*` 用。 |
| `sub_10021AC0` | ⚠️ 可不用 | 它只做 `CopyRect(lprcDst, this+3)`，返回固定矩形。帧差需要动态结果，通常不需要它；若首帧全屏矩形正好等于 `this+3`，可保留用于首帧。 |
| `sub_10020710` | 🔁 可替换 | 从调用点看它就是“往 `OutBuffer` 填 `UpdateRects`”。可以直接把 `sub_10020710(OutBuffer)` 换成 `ComputeDirtyRects(OutBuffer, ...)`；若 `sub_10020710` 还有别的副作用（如更新内部状态、时间戳），需保留那些副作用后再覆盖 `OutBuffer`。 |
| `sub_1000FE30(a1)` 返回的 `v16` | ⚠️ 保留 | `v16` 作为 `v5` 传给 `sub_100144D0`，`sub_10013B40` 会用它额外加一个矩形（`v5+4/8/20/24/32/36` 算出的 `rcSrc2`）。若只想用帧差结果，可传 `0` 或让该分支失效；若保留，它与全屏/帧差矩形求并集后通常仍是子集，但可能扩大区域。 |

### 复用后的调用形态

```c
// hHandle 分支
GdiFlush();
ComputeDirtyRects(&Src, bits, w, h, stride, bpp);   // 填 UpdateRects
sub_100144D0(&Src, 0);                               // 消费端不变

// 超时分支
GdiFlush();
if (ComputeDirtyRects(OutBuffer, bits, w, h, stride, bpp))  // count>0
{
    if ( *(_DWORD *)(a1 + 656) )
        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
    else
        sub_100144D0(OutBuffer, v16);
    ...
}
```

这样：
- **脏矩形来源**换成 `bits` 的帧间差异；
- **消费端**（`sub_100144D0`/`sub_10014DB0`/`sub_10013B40` 及其内部区域函数）全部复用，不改一行；
- **不改 `sub_10013B40` 的矩形依据**，也不改成全屏，完全由帧差结果驱动；
- `count == 0` 时 `sub_10013B40` 直接返回 0，自然跳过静态帧编码。

### 仍需确认的信息

1. `bits` 的宽/高/stride/bpp 从哪个偏移或 `BITMAPINFOHEADER` 字段取，`biHeight` 正负。
2. `sub_10020710` 除了填 `OutBuffer` 外是否还有副作用（编码格式、时间戳、内部计数），若有需保留。
3. `v16`（即 `v5`）传 `0` 是否安全——它影响 `sub_10013B40` 的 `v5` 分支和格式判断（`a3 != *(v7+256)`）。
4. `bits` 的更新线程与 `sub_100157C0` 是否同一线程；若不同，`prev` 拷贝与比较需要同步或双缓冲，`GdiFlush` 只保证 GDI 批处理完成，不保证你的 `bits` 写入线程已完成。

---

### [29] USER · 2026-11-13T23:10:21.380Z · FINISHED

**用户：**

sub_100157C0
若使用hook完全重写……

---

### [30] ASSISTANT · 2026-11-13T23:10:21.375Z · FINISHED

**助手：**

## 结论

可以，但“完全重写”的现实形态是：**用 inline hook / 线程入口 hook 把 `sub_100157C0` 整个接管，在自己的函数里复刻原主循环骨架，内部继续按原地址调用那些 `sub_*` 子函数，只把脏矩形来源换成 `bits` 的帧差**。  
不是“从零重写整个采集线程”，而是“重写调度循环 + 复用所有子过程”。否则 `a1` 结构体、`a2/a3` 来源、H264 初始化、区域集合等都要逆向重写，风险极高。

---

## 1. Hook 点选择

`sub_100157C0` 的签名是：

```c
int __usercall sub_100157C0@<eax>(int a1@<ecx>, int a2@<ebp>, int a3@<edi>)
```

`a1` 在 `ecx`，`a2` 在 `ebp`，`a3` 在 `edi`，返回 `eax`。它内部 `GetCurrentThreadId`、`GetThreadDesktop`，结尾 `sub_1000EAB0(hObj)`，**基本可以确定是线程入口**。

### 推荐：函数头 inline hook + 汇编 trampoline

```
sub_100157C0:
    jmp  My_100157C0_Stub
```

Stub 负责保存 `ecx/ebp/edi` 和返回地址，转成普通 C 调用：

```asm
My_100157C0_Stub:
    push ebp
    mov  ebp, esp
    push edi
    push ecx              ; a1
    push [ebp+4]          ; 返回地址（可选，用于识别调用者）
    ; 此时栈: ret, a1, saved_edi, saved_ebp
    ; 按 cdecl 传 a1, a2, a3
    mov  eax, [ebp-4]     ; 原 edi = a3? 注意顺序
    ...
```

更稳妥的做法是用 MinHook/Detours 的 `MH_CreateHook` 挂在函数头，hook 函数声明为：

```c
int __cdecl My_100157C0(int a1, int a2, int a3);
```

但 `a2@ebp`、`a3@edi` 不是栈参数，Detours 的 C 函数拿不到。所以需要**自定义汇编 thunk**：

```asm
My_100157C0_Thunk:
    ; 进入时: eax=?, ecx=a1, ebp=a2, edi=a3, 栈顶=返回地址
    push ebp
    mov  ebp, esp
    sub  esp, 8
    mov  [ebp-4], ecx     ; a1
    mov  [ebp-8], edi     ; a3
    ; a2 在 push ebp 之前的 ebp，即 [ebp]
    push [ebp]            ; a2
    push [ebp-8]          ; a3
    push [ebp-4]          ; a1
    call My_100157C0_C
    add  esp, 12
    leave
    ret
```

`My_100157C0_C(int a1, int a3, int a2)` 就是你的完整重写函数。原 `sub_100157C0` 不再执行（完全替换），所以不需要 trampoline 调原函数。

### 备选：Hook `CreateThread` / `_beginthreadex`

如果 `sub_100157C0` 是通过 `CreateThread(..., lpStartAddress=sub_100157C0, lpParameter=...)` 启动的，可以在 `CreateThread` hook 里判断 `lpStartAddress == sub_100157C0`，把入口换成自己的线程函数。但 `a1@ecx` 说明启动前有 trampoline 设置寄存器，`lpParameter` 未必直接是 `a1`，需要先找到那个 trampoline。**函数头 hook 更直接**。

---

## 2. 重写函数骨架

以下按原函数逐段翻译，只替换脏矩形部分。所有 `sub_*` 按原地址调用。

```c
// 帧差状态（文件级）
static BYTE*  g_prev = NULL;
static int    g_prevW = 0, g_prevH = 0, g_prevStride = 0, g_prevBpp = 0;
static BOOL   g_prevValid = FALSE;

int __cdecl My_100157C0_C(int a1, int a3, int a2)
{
    DWORD tid = GetCurrentThreadId();
    HANDLE hObj = GetThreadDesktop(tid);

    if (!sub_1000E9A0()) {
        int r = sub_1000EBE0(0);
        if (!r) return r;
    }

    // 句柄数组
    HANDLE Handles  = *(HANDLE*)(a1 + 424);
    HANDLE hHandle  = *(HANDLE*)(a1 + 428);
    HANDLE v32      = (HANDLE)sub_10020930();
    HANDLE hEvent   = *(HANDLE*)(a1 + 432);
    // 注意原代码 Handles..hEvent 是连续 4 个 HANDLE，WaitForMultipleObjects 用 &Handles
    // 若 a1+424..+432 不是连续布局，需按原样构造局部数组
    HANDLE hArr[4] = { Handles, hHandle, v32, hEvent };

    int v27 = 0;
    DWORD TickCount, v29;
    unsigned v25 = 0, v26 = 0;
    int v34;
    DWORD v28;
    RECT rc;
    BYTE OutBuffer[3204];          // = sizeof(UpdateRects)
    int Src;                       // 复用为 UpdateRects 起始
    RECT v39;

    // 初始化分支
    if (*(DWORD*)(a1 + 656) == 0) {
        // 首帧：帧差无 prev，输出全屏或原 RECT
        // 原代码: OutBuffer[0]=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0);
        // 改为：
        ComputeDirtyRects_First(OutBuffer, a1);   // 见第 3 节
        sub_100144D0((int)OutBuffer, 0);
    } else {
        sub_10013870(a3, a2);
    }

    int v10 = *(DWORD*)(a1 + 212);
    if (v10) v26 = 1000 / v10;
    v34 = *(DWORD*)(a1 + 212);
    TickCount = GetTickCount();
    v29 = TickCount;

    if (*(DWORD*)(a1 + 416))
        *(DWORD*)(a1 + 232) = 10;

    while (1) {
        // ---- 帧率节拍 ----
        while (1) {
            v28 = WaitForMultipleObjects(4, hArr, FALSE, *(DWORD*)(a1 + 232));
            int v13 = *(DWORD*)(a1 + 212);
            if (v34 != v13) {
                v26 = 0;
                if (v13) v26 = 1000 / v13;
                v34 = v13;
            }
            if (!v26 || GetTickCount() - TickCount >= v26)
                break;
            Sleep(TickCount + v26 - GetTickCount());
        }

        if (!sub_1000E9A0())
            sub_1000EBE0(0);

        if (!v28 || !WaitForSingleObject(hArr[0], 0))
            break;                          // 退出

        // ---- hHandle 事件 ----
        if (v28 == 1 || !WaitForSingleObject(hHandle, 0)) {
            ResetEvent(hHandle);
            if (*(DWORD*)(a1 + 656)) {
                sub_10013870(a3, a2);
            } else {
                // 原: Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);
                GdiFlush();
                ComputeDirtyRects((UpdateRects*)&Src, a1);   // 填 Src
                sub_100144D0((int)&Src, 0);
            }
            v27 = 1;
            ++v25;
            TickCount = GetTickCount();
            continue;
        }

        // ---- hEvent / 超时 ----
        if (v28 != 3 && WaitForSingleObject(hEvent, 0))
            goto LABEL_28;

        ResetEvent(hEvent);
        EnterCriticalSection((LPCRITICAL_SECTION)(a1 + 324));
        sub_10012480(a3, a2);              // 原 v21=a3, v23=a2
        if (sub_10011F80(/*v22,v24 未定义*/)) {
            LeaveCriticalSection((LPCRITICAL_SECTION)(a1 + 324));
            v29 = GetTickCount();
            v25 = 0;

LABEL_28:
            if (v28 == 258 && *(DWORD*)(a1 + 436)) {
                sub_100208E0();
            } else {
                void* v16 = (void*)sub_1000FE30(a1);
                if (v16) { v27 = 1; TickCount = GetTickCount(); }

                // 原: memset(OutBuffer,0,...); if (sub_10020710(OutBuffer)) {...}
                // 改为帧差：
                GdiFlush();
                int cnt = ComputeDirtyRects((UpdateRects*)OutBuffer, a1);
                if (cnt > 0) {
                    if (*(DWORD*)(a1 + 656))
                        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
                    else
                        sub_100144D0((int)OutBuffer, v16);
                    v27 = 1;
                    ++v25;
                } else {
                    // 原 else 分支：超时后强制刷新
                    if (v27 || GetTickCount() - TickCount <= *(DWORD*)(a1 + 232))
                        goto LABEL_46;
                    void* v18 = (void*)sub_1000FE30(a1);
                    GdiFlush();
                    if (ComputeDirtyRects((UpdateRects*)OutBuffer, a1) > 0) {
                        if (*(DWORD*)(a1 + 656))
                            sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v18);
                        else
                            sub_100144D0((int)OutBuffer, v18);
                    }
                    sub_1000FFE0(a1);
                    v27 = 0;
                    ++v25;
                }
                TickCount = GetTickCount();

LABEL_46:
                if (v28 == 2 || !WaitForSingleObject(v32, 0))
                    ResetEvent(v32);
            }
        } else {
            LeaveCriticalSection((LPCRITICAL_SECTION)(a1 + 324));
            OutputDebugStringW(L"InitialThreadProc InitH264 Failed!\n");
        }
    }

    // ---- 退出 ----
    if (!*(DWORD*)(a1 + 656)) {
        rc.left = 0; rc.top = 0; rc.right = 1; rc.bottom = 1;
        sub_10011990(&rc);
    }
    DWORD elapsed = (GetTickCount() - v29) / 1000;
    if (elapsed) {
        WCHAR buf[40] = {0};
        wsprintfW(buf, L"*** Frame Rate: %dfps ***\n", v25 / elapsed);
        OutputDebugStringW(buf);
    }
    sub_1002FDC0();
    return sub_1000EAB0(hObj);
}
```

要点：
- `WaitForMultipleObjects` 的 `&Handles` 在原代码里是 `&Handles`，即 `a1+424` 处连续 4 个 `HANDLE`。若实际布局不是连续，必须用局部数组 `hArr[4]`，不要直接传 `&Handles`。
- 原代码 `Handles/hHandle/v32/hEvent` 是栈上连续变量，`WaitForMultipleObjects(4u, &Handles, ...)` 依赖这个连续布局。重写时必须用 `hArr`。
- `sub_10012480(v21, v23)` 中 `v21=a3`、`v23=a2`；`sub_10011F80(v22, v24)` 的两个参数在原代码里未初始化（IDA 反编译缺失），重写时需按实际调用约定补上，**这是一个信息缺口**。
- `sub_10013870(a3, a2)` 的原型 IDA 标为 `__thiscall (int this)`，但调用传了两个参数，说明原型识别有误，需按实际汇编确认。

---

## 3. 帧差模块（替换脏矩形）

```c
typedef struct { DWORD count; RECT rects[200]; } UpdateRects;

// 返回 count；Out 布局与 sub_10013B40 期望的 Src 完全一致
int ComputeDirtyRects(UpdateRects* Out, int a1)
{
    // 从 a1 取 bits / w / h / stride / bpp
    BYTE* bits   = GetFrameBits(a1);      // 你的像素指针，指针不变
    int   w      = GetFrameWidth(a1);
    int   h      = GetFrameHeight(a1);
    int   stride = GetFrameStride(a1);
    int   bpp    = GetFrameBpp(a1);       // 1/2/3/4

    Out->count = 0;
    if (!bits || w <= 0 || h <= 0) return 0;

    // 尺寸变化或首次：全屏
    if (!g_prevValid || w != g_prevW || h != g_prevH ||
        stride != g_prevStride || bpp != g_prevBpp) {
        if (g_prev) free(g_prev);
        g_prev = (BYTE*)malloc((size_t)stride * h);
        g_prevW = w; g_prevH = h; g_prevStride = stride; g_prevBpp = bpp;
        g_prevValid = TRUE;
        memcpy(g_prev, bits, (size_t)stride * h);
        Out->count = 1;
        Out->rects[0] = (RECT){0, 0, w, h};
        return 1;
    }

    // 分块比较，合并矩形（见上一轮给出的 ComputeFrameDiffRects）
    FrameDiff(bits, g_prev, w, h, stride, bpp, Out);

    memcpy(g_prev, bits, (size_t)stride * h);
    return (int)Out->count;
}

// 首帧：没有 prev，输出全屏
int ComputeDirtyRects_First(void* OutBuf, int a1)
{
    UpdateRects* u = (UpdateRects*)OutBuf;
    int w = GetFrameWidth(a1), h = GetFrameHeight(a1);
    u->count = 1;
    u->rects[0] = (RECT){0, 0, w, h};
    // 同时初始化 prev
    ...
    return 1;
}
```

- `Out` 直接传 `(UpdateRects*)&Src` 或 `(UpdateRects*)OutBuffer`，与 `sub_100144D0` 的 `Src` 格式一致。
- `count == 0` 时 `sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37` 直接跳过编码，静态帧不编码。
- `GdiFlush()` 在比较前调用，确保 GDI 批处理完成。

---

## 4. 需要按原地址调用的 `sub_*` 及调用约定

“完全重写”仍要调用这些，必须匹配调用约定：

| 函数 | 原调用 | 约定 | 备注 |
|---|---|---|---|
| `sub_1000E9A0()` | 无参 | cdecl | |
| `sub_1000EBE0(0)` | 1 参 | cdecl | |
| `sub_10020930()` | 无参 | cdecl | 返回句柄 |
| `sub_10021AC0(RECT*)` | `__thiscall(this, lprcDst)` | this=ecx | 首帧可不用 |
| `sub_100144D0(Src, v5)` | `__userpurge @eax(a1@ecx, Src, a3, a4)` | **ecx=a1, 栈=Src/a3/a4** | 需汇编 wrapper 或函数指针强制转换 |
| `sub_10014DB0(cs, v16)` | 2 参 | 需确认 | 第一参是 `LPCRITICAL_SECTION` |
| `sub_10013B40(Src, v5, left, a5)` | `__thiscall` | 内部调用 | 不直接调 |
| `sub_10013870(a3,a2)` | IDA 标 `__thiscall(this)` 但传 2 参 | **需按汇编确认** | 原型不可信 |
| `sub_1000FE30(a1)` | 1 参 | cdecl | 返回 v16 |
| `sub_10020710(OutBuffer)` | 1 参 | cdecl | 被帧差替换，但可能有副作用 |
| `sub_1000FFE0(a1)` | 1 参 | cdecl | |
| `sub_100208E0()` | 无参 | cdecl | |
| `sub_10012480(v21,v23)` | 2 参 | 需确认 | |
| `sub_10011F80(v22,v24)` | 2 参 | 需确认 | 原代码参数未初始化 |
| `sub_10011990(&rc)` | 1 参 | cdecl | |
| `sub_1002FDC0()` | 无参 | cdecl | |
| `sub_1000EAB0(hObj)` | 1 参 | cdecl | |

`sub_100144D0` 是 `__userpurge @<eax>(int a1@<ecx>, void *Src, int a3, char a4)`，在 C 里直接声明成 `int __fastcall sub_100144D0(int a1, int dummy, void* Src, int a3, char a4)` 也不完全对，因为 `Src/a3/a4` 在栈上而 `a1` 在 ecx。最稳妥是写汇编 wrapper：

```asm
Call_100144D0:
    ; 栈: Src, a3, a4, ret
    mov  ecx, [esp+4]     ; a1? 需要单独传
    ...
```

或者用 `__declspec(naked)` 包一层，按实际寄存器/栈布局传参。**这是“完全重写”最大的工程风险**：所有 `__usercall/__userpurge` 函数都要手写 thunk。

---

## 5. 与“最小 hook”的对比

| 方案 | 改动量 | 风险 | 适用 |
|---|---|---|---|
| 最小 hook：只替换脏矩形来源 | 小 | 低 | 推荐；只改 `sub_100157C0` 三处 `Src/OutBuffer` 的填充 |
| Hook `sub_10020710`/`sub_10021AC0` 返回帧差 | 中 | 中 | 不改主循环，但 `sub_10020710` 副作用需保留 |
| **完全重写 `sub_100157C0`** | 大 | 高 | 需要复刻全部调度、调用约定、退出清理 |

完全重写的收益是“主循环完全可控”，但代价是：
- `sub_100144D0` 等 `__usercall` 要手写 thunk；
- `sub_10011F80` 的原参数在原反编译里就是未初始化，重写时无法确定正确值；
- `a1` 结构体偏移（`+212/+232/+240/+256/+416/+424..432/+436/+440/+484/+656/+660/+664/+672/+676`）必须全部确认，错一个就崩；
- 退出路径 `sub_10011990`、`sub_1002FDC0`、`sub_1000EAB0` 必须完全一致，否则桌面句柄/线程资源泄漏。

---

## 6. 信息缺口

1. `sub_100157C0` 的启动方式：是 `CreateThread` 直接入口，还是 trampoline 设置 `ecx/ebp/edi` 后跳入？决定 hook 点。
2. `a1` 结构体完整布局，尤其 `+484`（bits 来源）、`+256`（bpp?）、`+240`（帧矩形）、`+204`（stride?）。
3. `sub_100144D0`、`sub_10013870`、`sub_10012480`、`sub_10011F80`、`sub_10014DB0` 的真实调用约定和参数（IDA 原型部分不可信）。
4. `sub_10020710` 除填 `OutBuffer` 外的副作用（时间戳、编码格式、内部计数）。
5. `sub_10011F80` 的两个参数在原代码中未初始化，需看汇编确认实际传入的寄存器/栈值。
6. `bits` 的更新线程与采集线程是否同一线程；若不同，`prev` 拷贝与比较需双缓冲或锁。

**建议**：若目标只是“脏矩形换成帧差”，优先用最小 hook（只改三处填充点，或在 `sub_10020710`/`sub_10021AC0` 出口覆盖结果），不要完全重写。完全重写只在确实需要重构调度逻辑时采用，并且要先补齐上述信息。

---

### [31] USER · 2026-11-13T23:48:29.305Z · FINISHED
附件：B8 98 19 00 00 E8 86 FC 01 00 A1 04 85 5F 01 33 C4.txt (3410B)

**用户：**

sub_100157C0
在中间插个jmp，执行替换后的逻辑，然后跳回
可以使用masm(.asm)

---

### [32] ASSISTANT · 2026-11-13T23:48:29.296Z · FINISHED

**助手：**

下面按你给的机器码给出可落地的插桩点、MASM 代码和复用结论。

---

## 1) 需要改 `sub_100157C0` 的哪些部分

以函数起始 `sub_100157C0` 为偏移 0，原字节码中与脏矩形产生有关的位置是：

| 偏移 | 原逻辑 | 作用 |
|---|---|---|
| `0x83` | `OutBuffer[0]=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0)` | 初始化/首帧脏矩形 |
| `0x264` | `call sub_10020710` | 主路径取脏矩形到 `OutBuffer` |
| `0x2C4` | `call sub_10020710` | 超时重试路径取脏矩形到 `OutBuffer` |
| `0x369` | `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0)` | `hHandle` 事件分支脏矩形 |

你只需要替换这 4 处的**脏矩形来源**，后面的 `sub_100144D0` / `sub_10014DB0` 完全不动。

具体插桩建议：

- `0x83`：5 字节 `jmp MyInitStub`，跳过 `sub_10021AC0`，由 `MyInitStub` 填 `UpdateRects` 后跳到 `0x9B`。
- `0x264`：把 `call sub_10020710` 直接改成 `call MyComputeDirty`，参数仍是栈上的 `OutBuffer` 指针。
- `0x2C4`：同上。
- `0x369`：7 字节处 `jmp MyHHandleStub + NOP NOP`，由 stub 填 `Src` 后跳到 `0x388`。

`MyComputeDirty` 的输入就是 `UpdateRects*`，布局：

```c
struct UpdateRects {
    DWORD count;
    RECT  rects[200];
}; // sizeof = 4 + 200*16 = 3204
```

正好等于原 `OutBuffer[3204]`，也等于 `Src` 那块栈空间，所以 `sub_10013B40` 无需改。

---

## 2) 能否复用原先脏矩形相关函数

**可以，消费端全部复用。**

| 函数 | 是否复用 | 说明 |
|---|---|---|
| `sub_100144D0` | ✅ | 第二参数就是 `count + RECT[]`，直接传 `UpdateRects*` |
| `sub_10014DB0` | ✅ | 同上，临界区版本 |
| `sub_10013B40` | ✅ | 开头读 `*(DWORD*)Src`，后面 `Src+4` 逐 RECT 与 `this+240` 求交，逻辑不变 |
| `sub_10023E70` / `sub_10024010` / `sub_10023F70` / `sub_100219E0` / `sub_10024170` | ✅ | 都在 `sub_10013B40` 内部，继续做区域并集/边界/转链表 |
| `OutBuffer[3204]` | ✅ | 直接作为 `UpdateRects` 输出缓冲 |
| `Src + v39` 栈区域 | ✅ | 大小也正好 3204，`Src` 起点就是 `UpdateRects*` |
| `sub_10021AC0` | ❌ 替换 | 固定复制 `this+3`，不再用于动态帧差 |
| `sub_10020710` | ❌ 替换 | 原脏矩形来源，改为帧差结果；若它还有副作用需先调用原函数再覆盖缓冲 |

即：**只换生产者，不换消费者**。

---

## 3) MASM 代码

### 3.1 全局变量与外部 C 函数

```asm
.386
.model flat, stdcall
option casemap:none

extern CComputeDirtyRects:PROC

.data
g_bits          dd 0        ; 你的 DIB Section 像素指针，固定不变
g_prev          dd 0        ; 上一帧副本
g_width         dd 0
g_height        dd 0
g_stride        dd 0
g_bpp           dd 0
g_valid         dd 0

g_init_after_fill      dd 0 ; = base + 0x9B
g_hHandle_after_fill   dd 0 ; = base + 0x388

.code
```

C 侧函数原型建议：

```c
int CComputeDirtyRects(
    struct UpdateRects *out,
    BYTE *bits,
    BYTE *prev,
    int width,
    int height,
    int stride,
    int bpp,
    int *valid);
```

内部先 `GdiFlush()`，再分块比较 `bits` 与 `prev`，填 `out->count/rects`，最后 `memcpy(prev,bits,stride*height)`，返回 `count`。尺寸变化或 `*valid==0` 时返回全屏 1 个 RECT。

### 3.2 统一填充函数

```asm
; int __cdecl MyComputeDirty(struct UpdateRects *out)
; 调用时 [esp+4] = out
MyComputeDirty proc
    push ebx
    push esi
    push edi
    push ebp

    mov eax, [esp+20]          ; 原始 [esp+4] = out

    push offset g_valid
    push g_bpp
    push g_stride
    push g_height
    push g_width
    push g_prev
    push g_bits
    push eax
    call CComputeDirtyRects
    add esp, 32

    ; eax = count
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
MyComputeDirty endp
```

### 3.3 初始化分支 stub：对应 `0x83`

原 `0x83` 处 `esp = E`，`OutBuffer` 起点为 `E + 0x4C`。

```asm
MyInitStub proc
    push eax
    push ecx
    push edx

    lea eax, [esp + 12 + 4Ch]  ; = 原 E + 0x4C
    push eax
    call MyComputeDirty
    add esp, 4

    pop edx
    pop ecx
    pop eax

    jmp dword ptr [g_init_after_fill] ; 跳到 base+0x9B
MyInitStub endp
```

`0x83` 处写 5 字节 `E9 rel32`，替换原 `8D 44 24 50 50`。

### 3.4 `hHandle` 分支 stub：对应 `0x369`

原 `0x369` 处 `esp = E`，`Src` 起点为 `E + 0xCD0`（`Src` 的 count，`v39` 在其 +4）。

```asm
MyHHandleStub proc
    push eax
    push ecx
    push edx

    lea eax, [esp + 12 + 0CD0h] ; = 原 E + 0xCD0
    push eax
    call MyComputeDirty
    add esp, 4

    pop edx
    pop ecx
    pop eax

    mov edi, 1
    jmp dword ptr [g_hHandle_after_fill] ; 跳到 base+0x388
MyHHandleStub endp
```

`0x369` 处原 7 字节 `8D 94 24 D4 0C 00 00`，改成：

```asm
E9 rel32    ; jmp MyHHandleStub
90 90       ; nop nop
```

### 3.5 主路径两个 `sub_10020710` 调用：对应 `0x264`、`0x2C4`

这两处调用前都已 `push` 了 `OutBuffer` 指针，所以 `MyComputeDirty` 里 `[esp+4]` 正好是 `UpdateRects*`。

把：

```asm
0x264: E8 E8 AC 00 00   call sub_10020710
0x2C4: E8 74 AC 00 00   call sub_10020710
```

改为：

```asm
0x264: E8 rel32         call MyComputeDirty
0x2C4: E8 rel32         call MyComputeDirty
```

调用后的 `add esp,0x10` / `add esp,4`、`test eax,eax`、`je ...` 全部保持不变。

### 3.6 打补丁的辅助函数

```asm
; void Patch5(void *pPatch, void *pTarget)
Patch5 proc
    push esi
    push edi

    mov esi, [esp+12]      ; pPatch
    mov edi, [esp+16]      ; pTarget

    mov eax, edi
    sub eax, esi
    sub eax, 5

    mov byte ptr [esi], 0E9h
    mov dword ptr [esi+1], eax

    pop edi
    pop esi
    ret
Patch5 endp

; void PatchCall5(void *pPatch, void *pTarget)
PatchCall5 proc
    push esi
    push edi

    mov esi, [esp+12]
    mov edi, [esp+16]

    mov eax, edi
    sub eax, esi
    sub eax, 5

    mov byte ptr [esi], 0E8h
    mov dword ptr [esi+1], eax

    pop edi
    pop esi
    ret
PatchCall5 endp
```

写之前 `VirtualProtect` 改可写，写后 `FlushInstructionCache`。

---

## 4) 关键注意点

1. **`bits` 的 stride/bpp**：DIB Section 的 stride 通常是  
   `stride = ((width * bpp + 31) & ~31) / 8;`  
   注意 `biHeight < 0` 时像素自上而下。
2. **比较前 `GdiFlush()`**：`sub_10013B40` 内部有 `GdiFlush`，说明绘制是批处理异步的，帧差前必须 flush。
3. **`prev` 尺寸变化**：宽高/stride 变化时让 `g_valid=0`，`CComputeDirtyRects` 返回全屏 1 个 RECT。
4. **`UpdateRects` 200 上限**：块合并溢出时降级为全屏 1 个 RECT。
5. **`sub_10020710` 副作用**：如果它除填 `OutBuffer` 外还更新内部状态/时间戳，需要先调用原 `sub_10020710`，再调用 `MyComputeDirty` 覆盖 `OutBuffer`；否则可直接替换。
6. **`v16` 参数**：`sub_100144D0(OutBuffer, v16)` 中 `v16` 仍会让 `sub_10013B40` 额外加入 `v5` 描述的矩形。若想纯帧差，可在调用处把 `v16` 改成 `0`；不改也只是与全屏/帧差矩形求并集，通常仍是子集。
7. **相对跳转范围**：`Patch5` 用 `E9 rel32`，stub 必须与原函数在 ±2GB 内；同模块内没问题，跨模块需在模块附近分配 trampoline。

---

### [33] USER · 2026-11-14T04:38:58.144Z · FINISHED

**用户：**

总结：用可视化节点方式表达逻辑（每一个函数都要）

---

### [34] ASSISTANT · 2026-11-14T04:38:58.140Z · FINISHED

**助手：**

下面用 Mermaid 节点图逐个表达五个函数的控制流。节点形状约定：

- `([...])` 开始/结束
- `[...]` 处理/调用
- `{...}` 判断
- `>...]` 输入/输出缓冲
- `[[...]]` 循环

---

## 1. `sub_100157C0` — 采集/编码主线程

```mermaid
flowchart TD
    A([sub_100157C0]) --> B[GetThreadDesktop<br/>GetCurrentThreadId]
    B --> C{sub_1000E9A0?}
    C -->|否| C1[sub_1000EBE0 0]
    C1 --> C2{返回0?}
    C2 -->|是| Z([return])
    C2 -->|否| D
    C -->|是| D[取句柄<br/>Handles=a1+424<br/>hHandle=a1+428<br/>hEvent=a1+432<br/>v32=sub_10020930]

    D --> E{a1+656 == 0?}
    E -->|是| E1[OutBuffer0=1<br/>sub_10021AC0 OutBuffer+4<br/>sub_100144D0 OutBuffer,0]
    E -->|否| E2[sub_10013870]

    E1 --> F[计算帧间隔 v26=1000/a1+212<br/>v34=a1+212<br/>TickCount=GetTickCount]
    E2 --> F
    F --> G{a1+416?}
    G -->|是| G1[a1+232=10]
    G -->|否| H
    G1 --> H[[外层 while 1]]

    H --> I[[内层 while 1]]
    I --> I1[WaitForMultipleObjects 4,Handles,0,a1+232<br/>v28=v14]
    I1 --> I2{a1+212 变化?}
    I2 -->|是| I2a[重算 v26<br/>v34=a1+212]
    I2a --> I3
    I2 -->|否| I3{v26==0 或<br/>GetTickCount-TickCount >= v26?}
    I3 -->|否| I4[Sleep 补偿] --> I1
    I3 -->|是| J

    J{sub_1000E9A0?} -->|否| J1[sub_1000EBE0 0] --> K
    J -->|是| K{v14==0 或<br/>Handles 有信号?}
    K -->|是| Z2([退出循环])
    K -->|否| L{v28==1 或<br/>hHandle 有信号?}

    L -->|是| L1[ResetEvent hHandle]
    L1 --> L2{a1+656?}
    L2 -->|是| L2a[sub_10013870]
    L2 -->|否| L2b[Src=1<br/>sub_10021AC0 &v39<br/>sub_100144D0 &Src,0]
    L2a --> L3[v27=1; ++v25; TickCount=GetTickCount]
    L2b --> L3
    L3 --> H

    L -->|否| M{v28!=3 且<br/>hEvent 有信号?}
    M -->|是| N[ResetEvent hEvent<br/>EnterCS a1+324<br/>sub_10012480<br/>sub_10011F80?]
    N -->|成功| N1[LeaveCS<br/>v29=GetTickCount<br/>v25=0] --> R
    N -->|失败| N2[LeaveCS<br/>OutputDebugString<br/>InitH264 Failed] --> H
    M -->|否| R

    R[v28==258 且 a1+436?]
    R -->|是| R1[sub_100208E0] --> H
    R -->|否| S[v16=sub_1000FE30<br/>memset OutBuffer<br/>sub_10020710 OutBuffer?]

    S -->|成功| S1{a1+656?}
    S1 -->|是| S1a[sub_10014DB0 OutBuffer,v16]
    S1 -->|否| S1b[sub_100144D0 OutBuffer,v16]
    S1a --> S2[v27=1; v17=GetTickCount; ++v25]
    S1b --> S2
    S2 --> S3[TickCount=v17] --> T

    S -->|失败| U{v27 或<br/>GetTickCount-TickCount <= a1+232?}
    U -->|是| T
    U -->|否| U1[v18=sub_1000FE30<br/>sub_10020710 OutBuffer?]
    U1 -->|成功| U2{a1+656?}
    U2 -->|是| U2a[sub_10014DB0]
    U2 -->|否| U2b[sub_100144D0]
    U2a --> U3
    U2b --> U3
    U1 -->|失败| U3[sub_1000FFE0<br/>v27=0; v17=GetTickCount; ++v25]
    U3 --> T

    T{v28==2 或<br/>v32 有信号?}
    T -->|是| T1[ResetEvent v32] --> H
    T -->|否| H

    Z2 --> W{a1+656 == 0?}
    W -->|是| W1[rc=0,0,1,1<br/>sub_10011990 &rc]
    W -->|否| X
    W1 --> X[v19=(GetTickCount-v29)/1000<br/>v19!=0: 输出 Frame Rate]
    X --> Y[sub_1002FDC0<br/>return sub_1000EAB0 hObj]
    Y --> Z
```

---

## 2. `sub_100144D0` — 编码/发送

```mermaid
flowchart TD
    A([sub_100144D0 Src,a3,a4]) --> B{a1+264 >= 100?}
    B -->|是| B1[return sub_100141B0 Src,a3]
    B -->|否| C[v37=sub_10012EF0 &v36]
    C --> D{sub_10013B40 Src,a3,0,&v36?}
    D -->|否| Z([return sub_10012F10])
    D -->|是| E[memcpy a1+216, a1+484,<br/>sub_10021A10 a1+484]
    E --> F{(sub_1000ECA0 a1+440 - 4) <= 3?}
    F -->|否| Z
    F -->|是| G[填 BITMAPINFOHEADER:<br/>v7+14=24, v7+16=0<br/>v8=a1+220; v8+28=24<br/>CopyRect v8+12, a1+240]

    G --> H[[遍历 v37 链表节点 v9]]
    H --> H1[xLeft = {v9[2],v9[3],v9[4],v9[5]}<br/>sub_10021990 &xLeft<br/>sub_10010670 &xLeft<br/>sub_100107E0 &xLeft]
    H1 --> I[v13=0; Src=0]
    I --> J{v13 < bottom-top?}
    J -->|否| J1[i=*i; 下一节点] --> H
    J -->|是| K[sub_100214C0 取行数据]
    K -->|失败| J1
    K -->|成功| L[v32=v31+40<br/>TickCount=GetTickCount<br/>memcpy a1+220+52, a1+216, 0x28<br/>v31_1=2365440<br/>EncodeToJPEGBuffer?]
    L -->|成功| M[虚函数 +52 发送<br/>v8=1179798856]
    L -->|失败| N[虚函数 +52 发送<br/>v8=1179798088]
    M --> O
    N --> O[统计:<br/>a1+268 += dt<br/>a1+276 += v32<br/>a1+280 += v20<br/>v8+8=GetTickCount<br/>SetRect v8+32<br/>v30=GetTickCount<br/>sub_1000FF90 a1+220,v8+4,0<br/>a1+272 += dt<br/>v13 += Src]
    O --> J

    J1 --> P[v24=i; i=*i; v10=v33]
    P --> H
    H -->|遍历完| Z
```

---

## 3. `sub_10013B40` — 脏矩形 → 区域集合 → 编码入口

```mermaid
flowchart TD
    A([sub_10013B40 Src,a3,left,a5]) --> B{*(DWORD*)Src == 0?}
    B -->|是| L37
    B -->|否| C{sub_1000FF30 &rc1,&a3?}
    C -->|否| Z0([return 0])
    C -->|是| D{EqualRect rc1, v7+240<br/>且 a3 == v7+256?}
    D -->|否| E[sub_100210B0<br/>sub_100229A0<br/>CopyRect v7+240,&rc1<br/>v7+256=a3]
    E --> F{a3 <= 8?}
    F -->|是| Z0
    F -->|否| G{left?}
    G -->|是| G1[sub_10022D20 v7+440,v7+240<br/>EnterCS v7+324<br/>sub_10012480<br/>sub_10011F80?]
    G1 -->|失败| G1a[LeaveCS<br/>OutputDebugString<br/>InitH264 Failed] --> Z0
    G1 -->|成功| G1b[LeaveCS] --> L12
    G -->|否| G2[memcpy a1+216, a1+484,<br/>sub_10021A10] --> L12
    D -->|是| L12

    L12[sub_10023E70 v7+620]
    L12 --> H{*(DWORD*)Src?}
    H -->|是| H1[[遍历 Src+4 的 RECT 数组]]
    H1 --> H1a[IntersectRect &rcDst, v7+240, rect<br/>sub_10024010 &rcDst]
    H1a --> H1b{还有矩形?}
    H1b -->|是| H1a
    H1b -->|否| I
    H -->|否| I

    I{v5 且 v5[0]&3<br/>且 v5[16]&7?}
    I -->|是| I1[算 rcSrc2<br/>IntersectRect &rcDst,v7+240,&rcSrc2<br/>sub_10024010 &rcDst]
    I -->|否| J
    I1 --> J[sub_10023F70 &rc]
    J --> K{sub_100219E0 &rc >= 0x2000?}
    K -->|是| K1[sub_10024170 a5<br/>v16=a5]
    K -->|否| K2[v17=a5[1]; v18=*v17<br/>Srcd=sub_10012FB0 &rc<br/>sub_10012D20 1<br/>插入链表]
    K1 --> L
    K2 --> L[sub_10022260 v7+440<br/>sub_10021A40 v7+440<br/>GdiFlush]
    L --> M[[遍历 a5 链表节点 i]]
    M --> M1[rcSrc={i[2],i[3],i[4],i[5]}<br/>sub_10022D20 v7+440,&rcSrc]
    M1 --> M2{还有节点?}
    M2 -->|是| M1
    M2 -->|否| M3[GdiFlush; v6=1] --> L37

    L37{v5 且 v5[0]&3<br/>且 v5[16]&7?}
    L37 -->|否| P
    L37 -->|是| N[算 stride/size<br/>v30/v29/v28/v27]
    N --> N1{v5[0]&2?}
    N1 -->|否| N1a[v45=this] --> N3
    N1 -->|是| N2[分配/扩展 v45+640<br/>memset<br/>填头 v34]
    N2 --> N2a{v5[16]&1?}
    N2a -->|是| N2b[alpha 分支 memcpy 两平面]
    N2a -->|否| N2c[bit 掩码分支]
    N2b --> N3
    N2c --> N3
    N3[sub_10023A60 v34]
    N3 --> N4[sub_10023C60 v5+4,v5+8<br/>v45+648=v5+4<br/>v45+652=v5+8<br/>EnterCS v45+324<br/>rcSrc 头 = 1129664595,16,GetTickCount,v5+4|v5+8<<16<br/>sub_1000FF90 &rcSrc,16,0<br/>LeaveCS]
    N4 --> Z1([return 1])

    P{v6 且 v5?}
    P -->|是| P1{v7+648 != -1<br/>且 v7+652 != -1?}
    P1 -->|是| P2[sub_10023C60 v7+648,v7+652] --> Z2
    P1 -->|否| Z2
    P -->|否| Z2([return v6])
```

---

## 4. `sub_10021AC0` — 取刷新 RECT（单矩形）

```mermaid
flowchart TD
    A([sub_10021AC0 this,lprcDst]) --> B[CopyRect lprcDst, this+3]
    B --> C([return CopyRect 结果])
    B -.->|this 是 RECT*<br/>this+3 偏移 0x30| B
```

节点说明：

| 节点 | 含义 |
|---|---|
| `this` | 指向某对象/结构，`+0x30` 处存放刷新 RECT |
| `lprcDst` | 输出缓冲，调用方传 `OutBuffer+4` 或 `&v39` |
| `CopyRect` | 只做复制，不计算、不裁剪、不合并 |

---

## 5. `sub_10013870` — 通知/提交（非编码路径）

```mermaid
flowchart TD
    A([sub_10013870 this]) --> B{*(this+660)?}
    B -->|是| C[EnterCS this+140<br/>v6_1=this+140<br/>v6_4=0]
    C --> D[v2=sub_10013290 0x10,v6]
    D --> E{v2?}
    E -->|是| E1[初始化节点 v2[0..3]=0<br/>sub_100133F0 v2,v5<br/>SetEvent *(this+168)]
    E -->|否| F
    E1 --> F[LeaveCS this+140]
    F --> Z([return])

    B -->|否| G[v3=*(this+672)]
    G --> H{v3?}
    H -->|是| H1[v4=*(this+676)]
    H1 --> H2{v4?}
    H2 -->|是| H2a[sub_1000FF90 v3,v4,1]
    H2 -->|否| I
    H1 -->|否| I
    H -->|否| I

    I{*(this+664)?}
    I -->|是| I1[虚函数 +16<br/>this+664 对象]
    I -->|否| Z
    I1 --> Z
```

---

## 6. 五函数调用关系总览

```mermaid
flowchart LR
    A[sub_100157C0<br/>主循环] -->|正常帧| B[sub_100144D0<br/>编码/发送]
    A -->|初始化/hHandle| B
    A -->|a1+656!=0| C[sub_10013870<br/>通知/提交]
    A -->|取刷新 RECT| D[sub_10021AC0<br/>CopyRect this+3]

    B -->|脏矩形入口| E[sub_10013B40<br/>区域集合/编码入口]
    E -->|遍历 Src+4 RECT| F[IntersectRect + sub_10024010<br/>并入 v7+620]
    E -->|v5 矩形| F
    E -->|取边界| G[sub_10023F70 / sub_100219E0<br/>sub_10024170 / sub_10012FB0]
    E -->|提交帧| H[sub_1000FF90]

    C -->|SetEvent| I[this+168]
    C -->|提交| H

    D -->|输出| B
```

**核心结论**：`sub_10021AC0` 是单矩形刷新源，`sub_10013B40` 是多矩形区域集合与编码入口，`sub_100144D0` 是编码消费端，`sub_100157C0` 是调度主循环，`sub_10013870` 是事件通知旁路。替换脏矩形只需换 `sub_10021AC0` / `sub_10020710` 的产出，`sub_100144D0`、`sub_10013B40` 及其内部区域函数全部可复用。

---

### [35] USER · 2026-11-14T04:48:08.148Z · FINISHED

**用户：**

2.每个函数负责什么，哪些是汇聚的？

---

### [36] ASSISTANT · 2026-11-14T04:48:08.142Z · FINISHED

**助手：**

## 一、逐个函数职责

| 函数 | 角色 | 输入 | 输出/副作用 | 调用者 |
|---|---|---|---|---|
| `sub_100157C0` | **主线程调度器**：事件循环，决定何时采集、何时编码、何时通知，统计帧率 | `a1` 对象、4 个等待句柄 | 驱动 `sub_100144D0` / `sub_10013870`，更新帧率 | 线程入口 |
| `sub_100144D0` | **编码/发送执行器**：把脏矩形缓冲区变成编码帧并发送 | `Src`（`count+RECT[]`）、`v5` 格式信息 | 调 `sub_10013B40`，最终编码发送 | `sub_100157C0` 多处 |
| `sub_10013B40` | **脏矩形→区域集合→编码入口**：校验格式、矩形求交并入区域集合、取边界转链表、逐块编码、打包提交 | `Src` 脏矩形数组、`a3`/`v5` 格式、`a5` 容器 | 更新 `v7+620` 区域集合、`v45+640` 缓冲、`v45+648/652`，调 `sub_1000FF90` | `sub_100144D0` |
| `sub_10021AC0` | **单矩形刷新源**：只做 `CopyRect(lprcDst, this+3)` | 内部对象 `this` | 输出 1 个 RECT | `sub_100157C0` 两处 |
| `sub_10013870` | **事件通知/提交旁路**：向事件队列插节点并 `SetEvent`，或直接提交/调虚函数 | `this` | `SetEvent(this+168)`、`sub_1000FF90`、虚函数 `+16` | `sub_100157C0` |

---

## 二、调用与数据流

```mermaid
flowchart TD
    T([线程入口]) --> A[sub_100157C0<br/>主线程调度器]

    A -->|初始化分支<br/>OutBuffer=1+RECT| B[sub_100144D0<br/>编码/发送执行器]
    A -->|hHandle 事件<br/>Src=1+RECT| B
    A -->|超时数据成功<br/>OutBuffer| B
    A -->|超时重试成功<br/>OutBuffer| B
    A -->|取刷新 RECT| D[sub_10021AC0<br/>单矩形刷新源]
    D -->|RECT 填入| B
    A -->|a1+656!=0| C[sub_10013870<br/>事件通知/提交旁路]

    B --> E[sub_10013B40<br/>脏矩形→区域集合→编码入口]
    E -->|Src+4 RECT 数组| F[IntersectRect + sub_10024010<br/>并入 v7+620]
    E -->|v5 算出的 rcSrc2| F
    E -->|取边界| G[sub_10023F70 / sub_100219E0<br/>sub_10024170 / sub_10012FB0]
    E -->|逐块编码| H[sub_10022D20 / sub_100214C0<br/>EncodeToJPEGBuffer]
    E -->|提交帧| I[sub_1000FF90]
    C -->|提交/SetEvent| I
```

---

## 三、汇聚点分析

“汇聚”分四层：**控制流汇聚、数据流汇聚、区域汇聚、提交汇聚**。

### 1. 控制流汇聚：`sub_100157C0` 的主循环体

所有等待源最终都回到同一个 `WaitForMultipleObjects` 返回点，再统一分派：

```mermaid
flowchart TD
    W[WaitForMultipleObjects<br/>Handles 4 个 + 超时 a1+232] --> R{v28 分派}
    R -->|v28==0 或 Handles| X[退出循环]
    R -->|v28==1 或 hHandle| H1[hHandle 分支<br/>ResetEvent + 编码]
    R -->|v28!=3 且 hEvent| H2[hEvent 分支<br/>CS + InitH264]
    R -->|超时 258| H3[超时分支<br/>sub_100208E0 或取数据]
    H1 --> L[回到循环顶]
    H2 --> L
    H3 --> L
```

**汇聚特征**：4 个等待句柄 + 超时全部汇合到 `v28` 这一个分派变量；所有分支处理完都回到 `while(1)` 顶部。这是**控制流汇聚点**。

### 2. 数据流汇聚：`sub_100144D0` 入口

脏矩形有 **4 个来源**，全部汇聚到同一个函数：

| 来源 | 位置 | 缓冲区 |
|---|---|---|
| 初始化首帧 | `0x83` | `OutBuffer`（`count=1` + `this+3` RECT） |
| `hHandle` 事件 | `0x369` | `Src` + `v39`（`count=1` + RECT） |
| 超时数据成功 | `0x264` 后 | `OutBuffer`（`sub_10020710` 填充） |
| 超时重试成功 | `0x2C4` 后 | `OutBuffer`（`sub_10020710` 填充） |

```mermaid
flowchart LR
    S1[初始化 OutBuffer] --> B[sub_100144D0]
    S2[hHandle Src] --> B
    S3[超时 OutBuffer] --> B
    S4[重试 OutBuffer] --> B
    B --> E[sub_10013B40]
```

**汇聚特征**：不管脏矩形从哪来，格式统一为 `count + RECT[]`，入口只有一个。这是**数据流汇聚点**，也是你替换脏矩形来源时唯一需要动的地方。

### 3. 区域汇聚：`sub_10013B40` 的 `v7+620` 区域集合

`sub_10013B40` 内部有两个矩形来源，汇入同一个区域集合：

```mermaid
flowchart TD
    A[sub_10023E70 v7+620<br/>清空区域集合] --> B
    B[Src+4 的 RECT 数组] -->|逐个 IntersectRect| C[sub_10024010 &rcDst<br/>并入 v7+620]
    D[v5 的 rcSrc2] -->|IntersectRect| C
    C --> E[sub_10023F70 &rc<br/>取集合边界]
    E --> F{sub_100219E0 &rc >= 0x2000?}
    F -->|是| G[sub_10024170 a5<br/>转 a5 链表]
    F -->|否| H[sub_10012FB0 插入 a5 链表]
    G --> I[遍历 a5 链表<br/>sub_10022D20 逐块处理]
    H --> I
```

**汇聚特征**：
- `Src` 的 N 个矩形与 `v5` 的 1 个矩形，全部通过 `sub_10024010` 汇入 `v7+620`；
- 之后只操作 `v7+620` 的边界 `rc` 和派生链表 `a5`，原始矩形来源不再区分。

这是**区域汇聚点**。因为汇聚发生在 `sub_10013B40` 内部，所以你在外部把 `Src` 换成 `UpdateRects` 后，`v5` 矩形仍会并入，形成并集——这正是“复用消费端”的前提。

### 4. 提交汇聚：`sub_1000FF90`

两条完全不同的路径最终都调用同一个提交函数：

```mermaid
flowchart LR
    A[sub_10013B40 末尾<br/>rcSrc 头 + v5 数据] --> F[sub_1000FF90]
    B[sub_10013870 非事件分支<br/>this+672/676] --> F
```

**汇聚特征**：编码帧提交与旁路提交共用 `sub_1000FF90`。这是**提交汇聚点**，也是 Hook 帧完成时机的天然候选。

---

## 四、哪些是“源”，哪些是“汇聚”

```mermaid
flowchart LR
    subgraph 源
        S1[sub_10021AC0<br/>单矩形]
        S2[sub_10020710<br/>原脏矩形]
        S3[sub_1000FE30<br/>数据/格式]
        S4[v5 参数<br/>rcSrc2]
    end
    subgraph 汇聚
        C1[sub_100144D0 入口<br/>数据流汇聚]
        C2[sub_10013B40 v7+620<br/>区域汇聚]
        C3[sub_1000FF90<br/>提交汇聚]
        C4[sub_100157C0 主循环<br/>控制流汇聚]
    end
    S1 --> C1
    S2 --> C1
    S3 --> C1
    C1 --> C2
    S4 --> C2
    C2 --> C3
    C1 -.-> C4
    C4 -.-> C1
```

| 类别 | 函数/位置 | 说明 |
|---|---|---|
| **源** | `sub_10021AC0` | 单矩形刷新源，固定 `this+3` |
| **源** | `sub_10020710` | 原多矩形脏区源，输出到 `OutBuffer` |
| **源** | `sub_1000FE30` | 数据/格式来源，返回 `v16` 作 `v5` |
| **汇聚** | `sub_100144D0` 入口 | 4 个调用点汇合，统一 `count+RECT[]` 格式 |
| **汇聚** | `sub_10013B40` 的 `v7+620` | `Src` 数组 + `v5` 矩形汇入同一区域集合 |
| **汇聚** | `sub_1000FF90` | 编码提交与旁路提交共用 |
| **汇聚** | `sub_100157C0` 主循环 | 4 个等待源 + 超时汇合到 `v28` 分派 |
| **旁路** | `sub_10013870` | `a1+656!=0` 时走事件队列，不汇入 `sub_100144D0` |

---

## 五、对替换脏矩形的意义

- **唯一需要替换的是“源”**：把 `sub_10021AC0` / `sub_10020710` 的产出换成帧差 `UpdateRects`，或直接在 4 个调用点前填充缓冲区。
- **汇聚点全部可复用**：`sub_100144D0` 入口、`sub_10013B40` 的 `v7+620` 区域集合、`sub_1000FF90` 提交、`sub_100157C0` 主循环调度，均无需改动。
- **注意 `v5` 的二次汇聚**：`sub_100144D0(OutBuffer, v16)` 中 `v16` 非 0 时，`sub_10013B40` 会把 `v5` 矩形也并入 `v7+620`。若想纯帧差结果，`v16` 传 0 或在 `sub_10013B40` 禁用该分支。
- **`a1+656!=0` 的旁路**：`sub_10013870` 不经过 `sub_100144D0`，若该模式也要帧差，需要单独处理。

---

### [37] USER · 2026-11-14T04:55:02.608Z · FINISHED

**用户：**

每一个汇聚，每一个源有什么特点？按上游在前，下游在后排序

---

### [38] ASSISTANT · 2026-11-14T04:55:02.602Z · FINISHED

**助手：**

按数据流“上游 → 下游”排序，逐个说明源与汇聚的特点。

---

## 一、调度层汇聚（最上游）

### 汇聚 A：`sub_100157C0` 主循环的 `WaitForMultipleObjects` 分派

| 维度 | 特点 |
|---|---|
| 位置 | 主循环内，`v28 = WaitForMultipleObjects(4, &Handles, 0, a1+232)` |
| 汇入 | 4 个等待句柄（`Handles`/`hHandle`/`hEvent`/`v32`）+ 超时 `a1+232` |
| 分派 | `v28==1` 或 `hHandle` → 编码分支；`v28!=3` 且 `hEvent` → InitH264 分支；`v28==258` → 超时分支；`v14==0` 或 `Handles` → 退出 |
| 特点 | **控制流汇聚**：所有异步事件汇合到 `v28` 一个变量再分派；决定下游源/汇聚的调用时机；带帧率节拍 `v26=1000/a1+212` 和 `Sleep` 补偿 |
| 分支开关 | `a1+656` 决定走 `sub_100144D0` 主链还是 `sub_10013870` 旁路 |
| 可替换性 | 不需要替换；它是调度器，替换脏矩形只需改它调用的源 |

---

## 二、源（上游 → 下游）

### 源 1：`sub_10021AC0` — 单矩形刷新源

| 维度 | 特点 |
|---|---|
| 位置 | `sub_100157C0` 的初始化分支（`0x83`）和 `hHandle` 分支（`0x369`） |
| 产出 | 1 个 RECT，`CopyRect(lprcDst, this+3)`，偏移固定 `0x30` |
| 数量 | **固定 1 个**，调用方手动写 `count=1` |
| 固定/动态 | **固定**：不计算、不裁剪、不合并，只复制 |
| 触发频率 | 低：初始化一次 + `hHandle` 事件触发 |
| 格式 | 纯 RECT，无标志位；与 `count` 拼成 `count+RECT[]` |
| 可替换性 | **可直接替换**为帧差结果；替换后 `count` 和 `rects[]` 由新函数填 |
| 与下游关系 | 输出填入 `OutBuffer+4` 或 `&v39`，整体作为 `Src` 传给 `sub_100144D0` |

### 源 2：`sub_10020710` — 多矩形脏区源

| 维度 | 特点 |
|---|---|
| 位置 | `sub_100157C0` 主路径（`0x264`）和超时重试路径（`0x2C4`） |
| 产出 | `count + RECT[]` 写入 `OutBuffer`（3204 字节，正好 `sizeof(UpdateRects)`） |
| 数量 | **动态多矩形**，由内部状态决定 |
| 固定/动态 | **动态**：依赖采集/窗口状态，可能 0 个、1 个或多个 |
| 触发频率 | 高：每帧超时分支都调用 |
| 副作用 | 可能除填 `OutBuffer` 外还更新内部状态/时间戳（需确认） |
| 可替换性 | **可直接替换**为帧差函数；若保留副作用，先调原函数再覆盖 `OutBuffer` |
| 与下游关系 | 输出直接作为 `Src` 传给 `sub_100144D0(OutBuffer, v16)` |

### 源 3：`sub_1000FE30` — 数据/格式源

| 维度 | 特点 |
|---|---|
| 位置 | `sub_100157C0` 超时分支，`v16 = sub_1000FE30(a1)` |
| 产出 | 返回 `v16`，作为 `v5` 传给 `sub_100144D0` |
| 内容 | 不是矩形，是**格式/帧类型/尺寸信息**（`v5[0]&3`、`v5[16]&7`、`v5+4/8/20/24/32/36`） |
| 固定/动态 | 动态，依赖当前帧数据 |
| 触发频率 | 高：每帧成功取数据时 |
| 可替换性 | **不建议替换**；若只想用帧差矩形，可传 `0` 或在 `sub_10013B40` 禁用 `v5` 分支 |
| 与下游关系 | `v16` 非 0 时，`sub_10013B40` 会额外把 `v5` 算出的 `rcSrc2` 并入区域集合 |

### 源 4：`v5` 的 `rcSrc2` — 格式矩形源（`sub_10013B40` 内部）

| 维度 | 特点 |
|---|---|
| 位置 | `sub_10013B40` 内，条件 `!left && v5 && (v5[0]&3) && (v5[16]&7)` |
| 产出 | 1 个 RECT `rcSrc2`，由 `v5+4/8/20/24/32/36` 算出 |
| 数量 | **固定 1 个**，条件触发 |
| 固定/动态 | 半动态：由 `v5` 格式字段决定，不是像素差 |
| 处理 | `IntersectRect(&rcDst, v7+240, &rcSrc2)` 后 `sub_10024010(&rcDst)` 并入 `v7+620` |
| 可替换性 | 可禁用（删条件分支）或保留；保留时与 `Src` 矩形求并集，通常不扩大区域 |
| 与下游关系 | 与 `Src` 的 N 个矩形**同层汇聚**到 `v7+620`，是区域汇聚的第二个输入 |

---

## 三、数据流汇聚（中游）

### 汇聚 B：`sub_100144D0` 入口

| 维度 | 特点 |
|---|---|
| 位置 | `sub_100144D0(int a1, void *Src, int a3, char a4)` 入口 |
| 汇入 | **4 个调用点**：初始化 `OutBuffer`、`hHandle` 的 `Src`、超时 `OutBuffer`、重试 `OutBuffer` |
| 格式 | 统一为 `count + RECT[]`，`sizeof=3204` |
| 特点 | **数据流汇聚**：不管脏矩形从哪来，入口唯一；入口处有 `a1+264 >= 100` 短路转 `sub_100141B0`；`a1+656` 已在调用方决定走 `sub_10014DB0` 还是 `sub_100144D0` |
| 下游 | 调 `sub_10013B40(Src, a3, 0, &v36)`，把脏矩形交给区域汇聚 |
| 可替换性 | **完全复用**；只需保证 `Src` 是合法的 `count+RECT[]` |
| 注意 | 第二个参数 `v5` 非 0 时会把 `v5` 矩形带入下游区域汇聚 |

---

## 四、区域汇聚（中下游）

### 汇聚 C：`sub_10013B40` 的 `v7+620` 区域集合

| 维度 | 特点 |
|---|---|
| 位置 | `sub_10013B40` 内，`sub_10023E70(v7+620)` 清空后开始累积 |
| 汇入 | **2 个输入**：`Src+4` 的 N 个 RECT（逐个 `IntersectRect` + `sub_10024010`）；`v5` 的 `rcSrc2`（条件触发） |
| 处理 | 所有矩形先与 `v7+240`（显示区域）求交，再 `sub_10024010` 并入集合 |
| 输出 | `sub_10023F70(&rc)` 取集合边界 → `sub_100219E0(&rc)` 面积判断 |
| 分支 | 面积 `>= 0x2000` → `sub_10024170(a5)` 转链表；否则 `sub_10012FB0` 插入新节点 |
| 特点 | **区域汇聚 + 求并集 + 裁剪**；原始矩形来源到此不再区分；`GdiFlush` 保证像素就绪；`v7+620` 是区域并集的唯一容器 |
| 可替换性 | **完全复用**；外部只需保证 `Src` 格式正确，`v7+620` 的并集/裁剪/转链表逻辑不变 |
| 注意 | 若想“干掉 `v5` 依据”，需删掉 `v5` 条件分支；否则 `v5` 矩形会与帧差矩形求并集 |

---

## 五、提交汇聚（下游）

### 汇聚 D：`sub_1000FF90`

| 维度 | 特点 |
|---|---|
| 位置 | `sub_10013B40` 末尾（`rcSrc` 头 + 16 字节提交）和 `sub_10013870` 非事件分支（`v3,v4,1`） |
| 汇入 | **2 条路径**：编码帧提交、旁路直接提交 |
| 参数差异 | 编码路径传 `&rcSrc, 16, 0`（含 `1129664595` 标志、`GetTickCount`、`v5+4|v5+8<<16`）；旁路传 `v3, v4, 1` |
| 线程/锁 | 编码路径在 `EnterCriticalSection(v45+324)` 内调用 |
| 特点 | **提交汇聚**：不同来源的帧最终都走同一个提交函数；是 Hook 帧完成时机的天然候选 |
| 可替换性 | 不建议替换；若做帧差，可在其前后插桩统计 |

---

## 六、旁路（与主链并行）

### 旁路 E：`sub_10013870` 的 `SetEvent(this+168)` / 直接提交

| 维度 | 特点 |
|---|---|
| 位置 | `sub_100157C0` 中 `a1+656 != 0` 时调用 |
| 分支 1 | `*(this+660) != 0`：进 `this+140` 临界区，`sub_10013290(0x10)` 分配节点，`sub_100133F0`，`SetEvent(*(this+168))` |
| 分支 2 | `*(this+660) == 0`：`sub_1000FF90(v3,v4,1)` 或虚函数 `+16` |
| 特点 | **旁路汇聚/源**：不经过 `sub_100144D0`/`sub_10013B40`，走事件队列或直接提交；有自己的临界区 `this+140` |
| 与主链关系 | 与 `sub_100144D0` 主链**并行**，由 `a1+656` 二选一；若该模式也要帧差，需单独处理 |
| 可替换性 | 独立修改点；帧差结果无法直接复用主链的 `UpdateRects`，需另建队列节点格式 |

---

## 七、总排序图

```mermaid
flowchart TD
    A[汇聚A：sub_100157C0<br/>WaitForMultipleObjects 分派<br/>控制流汇聚/调度层] --> S1
    A --> S2
    A --> S3
    A --> P[旁路E：sub_10013870<br/>SetEvent/直接提交]

    S1[源1：sub_10021AC0<br/>单矩形·固定·低频]
    S2[源2：sub_10020710<br/>多矩形·动态·高频]
    S3[源3：sub_1000FE30<br/>格式/数据源 v5]

    S1 --> B[汇聚B：sub_100144D0 入口<br/>数据流汇聚·格式统一]
    S2 --> B
    S3 --> B

    B --> S4[源4：v5 rcSrc2<br/>sub_10013B40 内·条件触发]
    B --> C[汇聚C：sub_10013B40 v7+620<br/>区域汇聚·求并集·裁剪]
    S4 --> C

    C --> D[汇聚D：sub_1000FF90<br/>提交汇聚]
    P --> D
```

**一句话总结**：
- **最上游**是控制流汇聚 A，决定何时调用谁；
- **源层**依次是固定单矩形 `sub_10021AC0` → 动态多矩形 `sub_10020710` → 格式源 `sub_1000FE30` → 格式矩形 `v5 rcSrc2`；
- **中游**数据流汇聚 B 统一格式，**中下游**区域汇聚 C 求并集/裁剪，**下游**提交汇聚 D 统一提交；
- **旁路 E** 与主链并行，独立于 B/C。

---

### [39] USER · 2026-11-14T05:01:25.579Z · FINISHED

**用户：**

每一个源都是什么条件才调用的？

---

### [40] ASSISTANT · 2026-11-14T05:01:25.575Z · FINISHED

**助手：**

按数据流顺序，逐个源说明**调用条件**与**上游触发链**。

---

## 源 1：`sub_10021AC0` — 单矩形刷新源

**调用点 A：`sub_100157C0` 函数入口**

```c
v9 = *(_DWORD *)(a1 + 656) == 0;
...
if ( v9 )          // a1+656 == 0
{
    *(_DWORD *)OutBuffer = 1;
    sub_10021AC0((LPRECT)&OutBuffer[4]);
    sub_100144D0(OutBuffer, 0);
}
else               // a1+656 != 0
    sub_10013870(a3, a2);
```

条件链：
1. `sub_1000E9A0()` 为真，或 `sub_1000EBE0(0)` 返回非 0；
2. **`a1+656 == 0`**。

**调用点 B：主循环 `hHandle` 分支**

```c
if ( v28 == 1 || !WaitForSingleObject(hHandle, 0) )
{
    ResetEvent(hHandle);
    if ( *(_DWORD *)(a1 + 656) )
        sub_10013870(v21, v23);
    else {
        Src = 1;
        sub_10021AC0(&v39);
        sub_100144D0(&Src, 0);
    }
    ...
}
```

条件链：
1. `WaitForMultipleObjects` 返回 **`v28 == 1`**，**或** `WaitForSingleObject(hHandle, 0) == 0`（`hHandle` 有信号）；
2. **`a1+656 == 0`**。

**特点**：固定 1 个 RECT，低频（仅初始化 + `hHandle` 事件）；`a1+656 != 0` 时对应位置调用的是 `sub_10013870`，不是本源。

---

## 源 2：`sub_1000FE30` — 数据/格式源（`v5` 来源）

**调用点 A：LABEL_28 的 else 分支开头**

```c
LABEL_28:
    if ( v28 == 258 && *(_DWORD *)(a1 + 436) )
        sub_100208E0();
    else {
        v16 = (void *)sub_1000FE30(a1);
        if ( v16 ) { v27 = 1; TickCount = GetTickCount(); }
        memset(OutBuffer, 0, sizeof(OutBuffer));
        if ( sub_10020710(OutBuffer) ) { ... }
        ...
    }
```

**调用点 B：第一次 `sub_10020710` 失败后的重试路径**

```c
else {
    if ( v27 || GetTickCount() - TickCount <= *(_DWORD *)(a1 + 232) )
        goto LABEL_46;
    v18 = (void *)sub_1000FE30(a1);
    if ( sub_10020710(OutBuffer) ) { ... }
    ...
}
```

条件链：
1. 进入 `LABEL_28`，需满足：
   - 当前不是 `hHandle` 分支（即 `v28 != 1` 且 `hHandle` 无信号）；
   - **且**满足以下之一：
     - `v28 != 3` 且 `WaitForSingleObject(hEvent, 0) != 0`（`hEvent` 无信号）→ 直接 `goto LABEL_28`；
     - 或 `v28 == 3` / `hEvent` 有信号 → 执行 `ResetEvent(hEvent)` + `InitH264`，**`sub_10011F80` 成功**后落到 `LABEL_28`；
2. **排除** `v28 == 258 && *(a1+436) != 0`（超时且 `a1+436` 非零时走 `sub_100208E0`，不调本源）；
3. 重试路径额外要求：第一次 `sub_10020710` 返回假，**且 `v27 == 0`**，**且 `GetTickCount() - TickCount > *(a1+232)`**。

**特点**：返回 `v16`/`v18` 作为 `v5`，不是矩形；即使返回 0，`sub_10020710` 仍会被调用，但 `v5 == 0` 会让下游 `sub_10013B40` 的 `v5` 分支失效。

---

## 源 3：`sub_10020710` — 多矩形脏区源

**调用点 A：LABEL_28 的 else 分支**

```c
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) )
{
    if ( *(_DWORD *)(a1 + 656) )
        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
    else
        sub_100144D0(OutBuffer, v16);
    ...
}
```

**调用点 B：第一次失败后的重试**

```c
else {
    if ( v27 || GetTickCount() - TickCount <= *(_DWORD *)(a1 + 232) )
        goto LABEL_46;
    v18 = (void *)sub_1000FE30(a1);
    if ( sub_10020710(OutBuffer) )
    {
        if ( *(_DWORD *)(a1 + 656) )
            sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v18);
        else
            sub_100144D0(OutBuffer, v18);
    }
    sub_1000FFE0(a1);
    v27 = 0;
    ...
}
```

条件链：
1. 与源 2 相同的 `LABEL_28` 进入条件（`hHandle` 分支之外，`hEvent`/`InitH264` 路径成功，**排除** `v28 == 258 && a1+436 != 0`）；
2. 调用点 A 无条件执行（`memset` 后立即调用）；
3. 调用点 B 额外要求：调用点 A 返回假，**且 `v27 == 0`**，**且 `GetTickCount() - TickCount > *(a1+232)`**。

**特点**：输出 `count + RECT[]` 到 `OutBuffer`；`a1+656` 决定下游走 `sub_10014DB0` 还是 `sub_100144D0`；`sub_10020710` 本身返回值决定是否进入编码分支。

---

## 源 4：`v5` 的 `rcSrc2` — `sub_10013B40` 内部格式矩形源

```c
if ( !left && v5 && (*(_BYTE *)v5 & 3) != 0 && (*(_BYTE *)(v5 + 16) & 7) != 0 )
{
    ... 计算 rcSrc2 ...
    IntersectRect(&rcDst, (const RECT *)(v7 + 240), &rcSrc2);
    sub_10024010(&rcDst);
}
```

条件链：
1. **`Src->count != 0`**（否则 `sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37`，跳过整个区域汇聚，包括本源）；
2. `sub_1000FF30(&rc1, &a3)` 成功（否则 `return 0`）；
3. `left == 0`（`sub_100144D0` 调用 `sub_10013B40` 时固定传 `0`，通常满足）；
4. **`v5 != 0`**（即 `sub_100144D0` 的 `a3` 非零，对应 `sub_100157C0` 传的 `v16`/`v18` 非零；初始化/hHandle 分支传 `0`，不触发）；
5. **`(*(BYTE*)v5 & 3) != 0`**；
6. **`(*(BYTE*)(v5 + 16) & 7) != 0`**。

**特点**：半动态，由 `v5` 格式字段算出，不是像素差；与 `Src` 的 N 个矩形**同层汇聚**到 `v7+620`；只有超时分支传非零 `v16`/`v18` 时才可能触发。

---

## 旁路：`sub_10013870` — 事件通知/提交

**调用点 A：`sub_100157C0` 函数入口**

```c
if ( v9 ) { ... sub_100144D0 ... }
else       { sub_10013870(a3, a2); }
```

条件：**`a1+656 != 0`**（与源 1 的调用点 A 互斥）。

**调用点 B：主循环 `hHandle` 分支**

```c
if ( v28 == 1 || !WaitForSingleObject(hHandle, 0) )
{
    ResetEvent(hHandle);
    if ( *(_DWORD *)(a1 + 656) )
        sub_10013870(v21, v23);
    else { ... sub_10021AC0 ... }
    ...
}
```

条件：
1. `v28 == 1` 或 `hHandle` 有信号；
2. **`a1+656 != 0`**（与源 1 的调用点 B 互斥）。

**内部再分**：
- `*(this+660) != 0` → 进 `this+140` 临界区，`sub_10013290(0x10)` 分配节点，`sub_100133F0`，`SetEvent(*(this+168))`；
- `*(this+660) == 0` → `*(this+672)`/`*(this+676)` 有效时 `sub_1000FF90(v3, v4, 1)`；`*(this+664)` 有效时调虚函数 `+16`。

**特点**：不经过 `sub_100144D0`/`sub_10013B40`，与主链**并行**；`a1+656` 是主链与旁路的唯一开关。

---

## 总结表

| 源 | 调用点 | 关键调用条件 | 上游触发 |
|---|---|---|---|
| `sub_10021AC0` | `sub_100157C0` 入口 | `a1+656 == 0` | 函数启动 |
| `sub_10021AC0` | 主循环 `hHandle` 分支 | `v28==1` 或 `hHandle` 有信号，且 `a1+656==0` | `WaitForMultipleObjects` |
| `sub_1000FE30` | LABEL_28 else 开头 | 进入 LABEL_28 且 **非** `(v28==258 && a1+436)` | `hEvent`/`InitH264` 成功，或 `hEvent` 无信号且 `v28!=3` |
| `sub_1000FE30` | LABEL_28 重试路径 | 第一次 `sub_10020710` 失败，`v27==0`，且超时 `> a1+232` | 同上 |
| `sub_10020710` | LABEL_28 else 开头 | 进入 LABEL_28 且 **非** `(v28==258 && a1+436)` | 同上 |
| `sub_10020710` | LABEL_28 重试路径 | 第一次失败，`v27==0`，且超时 `> a1+232` | 同上 |
| `v5 rcSrc2` | `sub_10013B40` 内 | `Src->count!=0`、`left==0`、`v5!=0`、`v5[0]&3`、`v5[16]&7` | `sub_100144D0` 被调用且 `v5` 非零 |
| `sub_10013870` | `sub_100157C0` 入口 | `a1+656 != 0` | 函数启动 |
| `sub_10013870` | 主循环 `hHandle` 分支 | `v28==1` 或 `hHandle` 有信号，且 `a1+656!=0` | `WaitForMultipleObjects` |

**关键开关**：
- **`a1+656`** 决定走主链 `sub_100144D0`（源 1/2/3）还是旁路 `sub_10013870`；
- **`v28 == 258 && *(a1+436) != 0`** 决定超时分支是否跳过取脏矩形（走 `sub_100208E0`）；
- **`v27`** 与 **`a1+232`** 共同决定 `sub_10020710` 是否重试；
- **`v5` 非零 + 标志位** 决定 `sub_10013B40` 是否额外并入格式矩形。

---

### [41] USER · 2026-11-14T05:09:02.346Z · FINISHED

**用户：**

BOOL __cdecl sub_10020710(LPVOID lpOutBuffer)
{
  BOOL result; // eax
  DWORD BytesReturned; // [esp+4h] [ebp-4h] BYREF

  if ( dword_10048580 )
  {
    if ( dword_10048584 )
    {
      if ( lpBaseAddress )
      {
        qmemcpy(lpOutBuffer, lpBaseAddress, 0xC84u);
        return 1;
      }
    }
    else if ( dword_1004859C && dword_1004859C(0, lpOutBuffer) )
    {
      return 1;
    }
    return 0;
  }
  else
  {
    result = DeviceIoControl(hDevice, 0x222000u, 0, 0, lpOutBuffer, 0xC84u, &BytesReturned, 0);
    if ( result )
      return 1;
  }
  return result;
}

---

### [42] ASSISTANT · 2026-11-14T05:09:02.341Z · FINISHED

**助手：**

`sub_10020710` 的实现让之前“源 2”的定位更准确了：它不是一个单纯的多矩形脏区源，而是**脏矩形统一读取入口 / 三后端汇聚器**——对上层 `sub_100157C0` 它是源，对内部三个后端它是汇聚。

---

## 一、重新定位：`sub_10020710` 是“源 + 汇聚”双重身份

```mermaid
flowchart TD
    A[sub_100157C0<br/>调用点 0x264 / 0x2C4] --> B[sub_10020710<br/>统一读取入口<br/>输出 count+RECT[] 到 OutBuffer]
    B --> C{dword_10048580?}
    C -->|==0| D[DeviceIoControl<br/>hDevice, 0x222000<br/>驱动 IOCTL]
    C -->|!=0| E{dword_10048584?}
    E -->|!=0| F[lpBaseAddress?<br/>qmemcpy OutBuffer, lpBaseAddress, 0xC84]
    E -->|==0| G[dword_1004859C?<br/>回调 0,OutBuffer]
    D --> H[返回 1/0]
    F --> H
    G --> H
```

- **对上层**：它是“源 2”，输出 `UpdateRects`（`0xC84 = 3204`，正好 `sizeof(UpdateRects)`）。
- **对内部**：它是**三后端汇聚点**，三个后端互斥，按全局变量选择。

---

## 二、三个后端分支的条件与特点

### 后端 1：驱动 IOCTL（`dword_10048580 == 0`）

```c
result = DeviceIoControl(hDevice, 0x222000u, 0, 0, lpOutBuffer, 0xC84u, &BytesReturned, 0);
if ( result ) return 1;
```

| 维度 | 特点 |
|---|---|
| 条件 | `dword_10048580 == 0` |
| 数据来源 | 内核驱动 `hDevice`，IOCTL `0x222000` |
| 输出 | 驱动直接填 `lpOutBuffer` 的 `0xC84` 字节 |
| 特点 | **最底层、最异步**：脏矩形由驱动/采集端产生；用户态无法直接改内容，只能 hook `DeviceIoControl` 或改驱动 |
| 返回值 | `DeviceIoControl` 成功即 1，否则 0 |

### 后端 2：共享内存直读（`dword_10048580 != 0 && dword_10048584 != 0`）

```c
if ( lpBaseAddress ) {
    qmemcpy(lpOutBuffer, lpBaseAddress, 0xC84u);
    return 1;
}
return 0;
```

| 维度 | 特点 |
|---|---|
| 条件 | `dword_10048580 != 0` **且** `dword_10048584 != 0` **且** `lpBaseAddress != 0` |
| 数据来源 | 全局指针 `lpBaseAddress` 指向的共享内存/全局缓冲 |
| 输出 | `qmemcpy` 拷贝 `0xC84` 字节到 `lpOutBuffer` |
| 特点 | **同步、零开销**：直接 `memcpy`；生产者是外部（另一个线程/进程/模块），`sub_10020710` 只读不写；`lpBaseAddress` 为空时返回 0 |
| 返回值 | 拷贝成功 1，`lpBaseAddress==0` 时 0 |

### 后端 3：回调注入（`dword_10048580 != 0 && dword_10048584 == 0`）

```c
else if ( dword_1004859C && dword_1004859C(0, lpOutBuffer) )
    return 1;
return 0;
```

| 维度 | 特点 |
|---|---|
| 条件 | `dword_10048580 != 0` **且** `dword_10048584 == 0` **且** `dword_1004859C != 0` |
| 数据来源 | 函数指针 `dword_1004859C(0, lpOutBuffer)`，调用时现场填充 |
| 输出 | 回调直接把 `UpdateRects` 写入 `lpOutBuffer` |
| 特点 | **最灵活**：回调在调用时执行，可现场计算；返回值非 0 表示成功；`dword_1004859C` 为空时返回 0 |
| 返回值 | 回调返回非 0 即 1，否则 0 |

---

## 三、对帧差方案的影响

之前 MASM 方案把 `0x264` / `0x2C4` 的 `call sub_10020710` 改成 `call MyComputeDirty`。有了这个实现，可以确认**签名完全兼容**：

```c
BOOL __cdecl sub_10020710(LPVOID lpOutBuffer);  // 原
int  __cdecl MyComputeDirty(struct UpdateRects *out); // 新，同参数同返回
```

### 方案 A：调用点直接替换（推荐，最小改动）

```asm
0x264: E8 rel32   ; call MyComputeDirty
0x2C4: E8 rel32   ; call MyComputeDirty
```

- 完全绕过 `sub_10020710` 的三后端状态机；
- 不依赖 `dword_10048580/84/9C/lpBaseAddress` 的当前值；
- 帧差结果直接填 `OutBuffer`，下游 `sub_100144D0` 不变；
- **注意返回值语义**：帧差无变化时返回 `1` 且 `count=0`，让下游 `sub_10013B40` 的 `if (!*(DWORD*)Src)` 跳过编码；不要返回 0，否则 `sub_100157C0` 会走“失败”分支触发重试和 `sub_1000FFE0`。

### 方案 B：利用回调后端（不改调用点，改全局变量）

若不想改 `sub_100157C0` 的机器码，可利用后端 3：

```c
// 初始化时
dword_10048580 = 1;   // 启用用户态后端
dword_10048584 = 0;   // 选择回调分支
dword_1004859C = MyFillRects; // 自定义回调

// 回调
BOOL __cdecl MyFillRects(int unused, struct UpdateRects *out) {
    GdiFlush();
    return CComputeDirtyRects(out, bits, prev, w, h, stride, bpp, &valid) >= 0;
}
```

- `sub_10020710` 原样调用，只是内部走回调；
- **优点**：不改机器码，只改变量；
- **风险**：`dword_10048580` 等全局变量可能被其他逻辑读取/修改，改它可能影响别处；需确认没有其他调用者依赖原值；回调线程与 `sub_100157C0` 同线程（因为 `sub_10020710` 是同步调用），同步简单。

### 方案 C：利用共享内存后端（不推荐）

```c
dword_10048580 = 1;
dword_10048584 = 1;
lpBaseAddress = &g_myUpdateRects; // 全局 UpdateRects
```

- 每次调用 `qmemcpy` 拷贝 `g_myUpdateRects`；
- **问题**：需要在 `sub_10020710` 被调用**之前**更新 `g_myUpdateRects`，否则拷贝旧数据；更新时机要么在 `sub_100157C0` 调用前插桩，要么另开线程持续更新——比方案 A/B 都复杂，且 `lpBaseAddress` 可能被其他代码使用。
- **不推荐**。

### 方案 D：Hook `DeviceIoControl`（仅当必须保留驱动后端）

- 若原程序默认走 `dword_10048580 == 0` 的 IOCTL 分支，且不能改变量，可 hook `DeviceIoControl`，在 `0x222000` 返回后覆盖 `lpOutBuffer` 为帧差结果；
- 缺点：hook 点更深，需处理 `BytesReturned` 和失败路径；不如方案 A 直接。

---

## 四、关键注意点

1. **`0xC84 = 3204 = sizeof(UpdateRects)`**：实现确认了 `OutBuffer` 布局就是 `count + RECT[200]`，之前推断正确。
2. **返回值语义**：`sub_10020710` 返回 1 表示“有脏矩形可编码”，0 表示“无/失败”。帧差无变化时应返回 1 + `count=0`，让 `sub_10013B40` 内部跳过编码，而不是返回 0 触发上层重试。
3. **全局变量状态**：`dword_10048580`、`dword_10048584`、`dword_1004859C`、`lpBaseAddress`、`hDevice` 是模块级全局，可能被初始化代码或其他调用者读写。方案 B/C 改它们前需确认没有其他消费者。
4. **线程安全**：`sub_10020710` 是同步调用，回调/拷贝都在 `sub_100157C0` 线程执行；若 `bits` 由其他线程更新，帧差前需 `GdiFlush()` + 必要的同步（双缓冲/临界区）。
5. **其他调用者**：`sub_10020710` 可能不只被 `sub_100157C0` 调用。方案 A 只改 `sub_100157C0` 的两个调用点，不影响其他调用者；方案 B/C 改全局变量会影响所有调用者，需全局评估。

---

## 五、修正后的源/汇聚排序

```mermaid
flowchart TD
    A[汇聚 A：sub_100157C0<br/>WaitForMultipleObjects 分派] --> B
    B[汇聚 B：sub_10020710<br/>三后端统一读取入口<br/>对上层是源，对内部是汇聚] --> C1
    B --> C2
    B --> C3
    C1[后端 1：DeviceIoControl<br/>dword_10048580==0]
    C2[后端 2：lpBaseAddress<br/>qmemcpy 共享内存]
    C3[后端 3：dword_1004859C<br/>回调现场填充]
    B --> D[汇聚 C：sub_100144D0 入口]
    D --> E[汇聚 D：sub_10013B40 v7+620<br/>区域并集/裁剪]
    E --> F[汇聚 E：sub_1000FF90<br/>提交]
```

**结论**：`sub_10020710` 是“源 2”的实现，内部是三后端汇聚。对帧差替换，**方案 A（调用点替换为 `MyComputeDirty`）最干净**；若想零机器码改动，**方案 B（设 `dword_10048580=1`、`dword_10048584=0`、`dword_1004859C=MyFillRects`）可行**，但需确认全局变量无其他消费者。

---

### [43] USER · 2026-11-14T05:12:59.613Z · FINISHED

**用户：**

对于__cdecl函数，只要用于重定向的函数签名正确，是否可以直接改call的函数地址

---

### [44] ASSISTANT · 2026-11-14T05:12:59.600Z · FINISHED

**助手：**

## 结论

**可以，但“签名正确”只是必要条件之一。** 对 `__cdecl` 来说，直接改 `call rel32` 的目标地址是最安全的替换方式，因为栈由调用者清理，callee 不需要知道参数个数。但要保证下面几项同时成立。

---

## 一、`__cdecl` 为什么特别适合直接改 `call`

x86 `__cdecl` 的栈布局：

```
调用前:  [esp]     = argN ... arg1 已压栈
call:    push retaddr; jmp target
callee:  [esp]     = retaddr
         [esp+4]   = arg1
         [esp+8]   = arg2
         ...
         ret        ; 只弹 retaddr，不清理参数
调用后:  add esp, N ; 调用者清理
```

关键点：

1. **栈平衡由调用者负责**：`call` 指令本身不关心 callee 读几个参数，`add esp, N` 在调用点写死。所以即使新函数参数个数不同，也**不会导致栈崩溃**（只会读错参数）。
2. **参数通过固定栈偏移读取**：callee 用 `[esp+4]`、`[esp+8]` 读参数，与调用点无关。
3. **返回值固定 `eax`**：新函数返回 `eax` 即可。

因此对 `__cdecl`，把 `call sub_10020710` 的 `rel32` 改成 `call MyComputeDirty`，只要 `MyComputeDirty` 也是 `__cdecl` 且按 `[esp+4]` 读参数，调用点完全无感。

---

## 二、必须同时满足的条件

| 条件 | 说明 | 不满足的后果 |
|---|---|---|
| **调用约定一致** | 原 `__cdecl`，新函数也必须 `__cdecl` | 若新函数是 `__stdcall`，callee `ret N` 与调用者 `add esp,N` 双重清栈 → 栈错位崩溃 |
| **参数布局兼容** | 参数个数、顺序、每个参数大小一致；新函数按相同 `[esp+4..]` 偏移读 | 读错参数，逻辑错误（栈不一定崩） |
| **返回值语义兼容** | 原返回 `BOOL` 在 `eax`，新函数也返回 `eax`；语义一致（1=有脏区，0=无/失败） | 上层分支走错，可能触发重试或跳过编码 |
| **callee-saved 寄存器** | `ebx/esi/edi/ebp` 若使用必须恢复 | 调用点依赖这些寄存器跨 call 保持，可能崩溃或逻辑错 |
| **rel32 范围** | 新函数地址与原 `call` 指令在 ±2GB 内 | `E8 rel32` 溢出，跳错地址 |
| **不依赖原函数特有副作用** | 原函数读全局变量、调 `DeviceIoControl`；新函数不做这些，调用者不能依赖它们 | 调用者若依赖原函数的时间戳/内部状态，行为改变 |
| **线程/重入语义一致** | 原函数同步、可重入；新函数也需如此 | 多线程下状态错乱 |

---

## 三、具体到 `sub_10020710`

```c
BOOL __cdecl sub_10020710(LPVOID lpOutBuffer);   // 原
BOOL __cdecl MyComputeDirty(struct UpdateRects *out); // 新
```

- 两者都是 `__cdecl`，参数都是 1 个指针（4 字节），返回值都是 `eax` 的 `BOOL`；
- 调用点 `0x264` / `0x2C4` 的 `call sub_10020710` 只压了 `OutBuffer` 一个参数，call 后 `add esp, 4` 或 `add esp, 0x10` 由调用者完成；
- `MyComputeDirty` 用标准 C 写，编译器自动 `[esp+4]` 读参、`ret` 不清理参数、`eax` 返回，完全兼容；
- 只改这两个调用点的 `rel32`，**不影响 `sub_10020710` 的其他调用者**（这是“改 call 地址”相对“改函数入口 `jmp`”的核心优势）；
- `sub_10020710` 的副作用（读 `dword_10048580/84/9C`、调 `DeviceIoControl`）被完全绕过，`sub_100157C0` 只用返回值和 `OutBuffer` 内容，不依赖这些副作用，安全。

### 需要特别留意的两点

1. **返回值语义**：帧差无变化时 `MyComputeDirty` 应返回 `1` 且 `out->count = 0`，让 `sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37` 跳过编码；**不要返回 0**，否则 `sub_100157C0` 会走“失败”分支，触发 `v27/v18` 重试和 `sub_1000FFE0`，行为改变。
2. **rel32 运行时计算**：不能硬编码偏移（ASLR 下模块基址变化）。补丁时按 `target - (call_addr + 5)` 计算，并 `VirtualProtect` + `FlushInstructionCache`。

---

## 四、不能直接改 `call` 地址的情况

以下情况**不能**简单改 `call rel32`，必须用 trampoline 或 stub：

| 情况 | 原因 | 处理 |
|---|---|---|
| **`__stdcall` / `__fastcall`** | callee 清栈，参数在寄存器/栈混合，签名不匹配会破坏栈或读错寄存器 | 新函数必须严格同约定；或 stub 转换 |
| **`__thiscall`** | `ecx` 传 `this`，新函数必须从 `ecx` 读或声明 `__thiscall` | 同上 |
| **`__usercall` / `__userpurge`**（如 `sub_100157C0@<eax>`、`sub_100144D0@<eax>`） | 参数在 `eax/ecx/edi/ebp` 等寄存器，非标准栈布局 | 必须写汇编 stub 按原寄存器读参，再转调 C 函数 |
| **返回结构体/浮点** | 隐藏指针或 `st0` 返回 | 签名必须完全一致 |
| **rel32 超出 ±2GB** | 新函数与原 call 距离太远 | 在附近分配 trampoline：`jmp [addr]` 或 `push addr; ret` |
| **原函数有 SEH/栈展开** | 改目标可能影响展开链 | 新函数自己保证不抛异常，或保留原函数入口包装 |
| **多调用点且需全局替换** | 改单个 call 只影响该点 | 若想全局替换，改函数入口 `jmp` 更合适，但会影响所有调用者 |

---

## 五、实现建议

### 最小改动（推荐）

只改 `sub_100157C0` 的两个调用点：

```asm
; 0x264: E8 E8 AC 00 00   call sub_10020710
; 0x2C4: E8 74 AC 00 00   call sub_10020710
; 改为:
0x264: E8 <rel32(MyComputeDirty - (0x264+5))>
0x2C4: E8 <rel32(MyComputeDirty - (0x2C4+5))>
```

运行时：

```c
void PatchCall(void* pCall, void* pTarget) {
    DWORD old;
    VirtualProtect(pCall, 5, PAGE_EXECUTE_READWRITE, &old);
    *(BYTE*)pCall = 0xE8;
    *(DWORD*)((BYTE*)pCall + 1) = (DWORD)pTarget - ((DWORD)pCall + 5);
    VirtualProtect(pCall, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), pCall, 5);
}
```

### 如果 `MyComputeDirty` 距离太远

在 `sub_100157C0` 附近分配 trampoline：

```asm
trampoline:
    jmp dword ptr [g_pMyComputeDirty]   ; 6 字节，绝对间接跳转
```

`call` 指向 trampoline，trampoline 再跳到远处的新函数。

---

## 六、一句话总结

**`__cdecl` 下，签名正确的重定向函数可以直接改 `call rel32`**，因为栈由调用者清理、参数按固定栈偏移读取、返回值在 `eax`；对 `sub_10020710` 这种 `BOOL __cdecl(LPVOID)` 尤其安全。但必须保证：调用约定一致、参数布局兼容、返回值语义一致、callee-saved 寄存器恢复、rel32 在 ±2GB 内、不依赖原函数副作用。`__stdcall`/`__thiscall`/`__usercall` 则不能简单照搬，需要 stub 转换。

---

### [45] USER · 2026-11-24T08:00:56.193Z · FINISHED

**用户：**

设置**矩形大小**的逻辑在哪里？结构体定义？

---

### [46] ASSISTANT · 2026-11-24T08:00:56.188Z · INCOMPLETE

**助手：**

基于目前给出的代码，**“矩形大小”并没有一个单独集中设置的函数**，它是在多处**隐含计算/复制**的。下面按“结构体定义 → 设置点 → 计算方式”分别说明，并指出哪些还缺实现。

---

## 一、结构体定义

### 1. `UpdateRects`（你给出的定义）

```c
struct UpdateRects {
    DWORD count;
    RECT  rects[200];
}; // sizeof = 4 + 200*16 = 0xC84 = 3204
```

这就是 `sub_10020710` 输出的 `OutBuffer`，也是 `sub_100144D0` 的 `Src`。`count` 是矩形个数，`rects[]` 是每个矩形的 `left/top/right/bottom`。

### 2. `BITMAPINFOHEADER`（编码图像头）

`sub_100144D0` 里对 `*(a1+216)` 和 `*(a1+220)` 写头：

```c
*(_WORD *)(v7 + 14) = 24;      // biBitCount
*(_DWORD *)(v7 + 16) = 0;      // biCompression = BI_RGB
*(_DWORD *)(v8 + 28) = 24;     // v8+28，可能是 biSizeImage 或其他字段
CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240));  // 图像矩形
```

`v7 = *(a1+216)` 是 `BITMAPINFOHEADER*`，像素从 `v7 + 40` 开始。`v8 = *(a1+220)` 是输出 DIB 头。**这里没有显式写 `biWidth/biHeight`**，说明宽高来自 `a1+240` 的 RECT 或 `a1+484` 的原始 DIB 头。

### 3. 显示区域矩形 `a1+240`

这是 `sub_10013B40` 中所有矩形求交的边界：

```c
IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240));
sub_10022D20(v7 + 440, (RECT *)(v7 + 240));
```

`a1+240` 是一个 `RECT`，表示当前显示/编码区域，它的 `right-left` 和 `bottom-top` 就是实际宽高。**它由外部设置，当前代码里看不到赋值点**。

### 4. 编码块尺寸结构（`v5` 相关）

`sub_10013B40` 里 `v5` 指向一个结构，字段偏移：

| 偏移 | 含义（推断） |
|---|---|
| `v5+0` | 标志位，`&3`、`&2`、`&1` |
| `v5+4` | 矩形 left / 块宽 |
| `v5+8` | 矩形 top / 块高 |
| `v5+16` | 格式标志，`&7`、`&1` |
| `v5+20` | 宽（像素） |
| `v5+24` | 高（像素） |
| `v5+32` | 偏移 x |
| `v5+36` | 偏移 y |
| `v5+44` | 像素数据起始 |

这个结构体的完整定义**未给出**。

### 5. 区域集合/链表节点

`sub_10013B40` 遍历 `a5` 链表节点 `i`，用 `i[2]..i[5]` 作 RECT；`sub_100144D0` 遍历 `v37` 链表节点 `v9`，用 `v9[2]..v9[5]` 作 RECT。节点结构：

```c
struct RectNode {
    /* +0x00 */ struct RectNode* next;   // 或 prev
    /* +0x04 */ struct RectNode* prev;   // 或 next
    /* +0x08 */ LONG left;
    /* +0x0C */ LONG top;
    /* +0x10 */ LONG right;
    /* +0x14 */ LONG bottom;
}; // 推断，具体顺序可能不同
```

`sub_10012EF0`、`sub_10012FB0`、`sub_10024170` 负责创建/插入这些节点，**实现未给出**。

---

## 二、“矩形大小”的设置点

### 1. 单矩形刷新 RECT：`sub_10021AC0`

```c
BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)
{
  return CopyRect(lprcDst, this + 3);
}
```

- `this + 3` 是 `RECT*` 指针算术，偏移 `3 * sizeof(RECT) = 0x30`；
- **矩形大小完全由 `this+0x30` 处的 RECT 决定**，`sub_10021AC0` 不计算，只复制；
- 这个 RECT 的赋值点**不在已给代码中**，需要找 `this+0x30` 的写入者。

### 2. 多矩形脏区：`sub_10020710` 三后端

- **IOCTL 后端**：`DeviceIoControl(hDevice, 0x222000, ..., lpOutBuffer, 0xC84, ...)`，矩形由**驱动**填，用户态看不到设置逻辑；
- **共享内存后端**：`qmemcpy(lpOutBuffer, lpBaseAddress, 0xC84)`，矩形由 `lpBaseAddress` 的生产者设置；
- **回调后端**：`dword_1004859C(0, lpOutBuffer)`，矩形由**回调函数**设置。

三种后端的矩形大小都不是 `sub_10020710` 自己算的。

### 3. 编码头矩形：`sub_100144D0`

```c
CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240));
```

- 把 `a1+240` 的显示区域矩形复制到输出 DIB 头偏移 `+12` 处；
- **大小来自 `a1+240`**，不是这里计算。

### 4. 逐块编码的 `xLeft`：`sub_100144D0`

```c
xLeft.left   = v9[2];
xLeft.top    = v9[3];
xLeft.right  = v9[4];
xLeft.bottom = v9[5];
sub_10021990((int)&xLeft, &xLeft);
sub_10010670(&xLeft);
sub_100107E0(&xLeft);
```

- 矩形来自链表节点 `v9[2..5]`；
- `sub_10021990`、`sub_10010670`、`sub_100107E0` 可能做**坐标转换、裁剪、对齐、合并**，但实现未给出，**无法确认它们是否修改大小**；
- 之后 `v13` 从 0 到 `xLeft.bottom - xLeft.top` 逐行编码，行高由 `sub_100214C0` 决定。

### 5. `SetRect(v8+32, ...)`：`sub_100144D0`

```c
SetRect((LPRECT)(v8 + 32), xLeft.left, v13 + xLeft.top, xLeft.right, (int)v22 + xLeft.top + v13);
```

- 这是**每块输出矩形**的设置点，大小 = `xLeft` 的宽 × 本块行数 `v22`；
- `v22 = Src`，由 `sub_100214C0` 返回，表示本块实际编码行数。

### 6. `sub_10013B40` 的 `rcSrc2`（`v5` 格式矩形）

```c
v13 = *(_DWORD *)(v5 + 8) - *(_DWORD *)(v5 + 36);
v14 = *(_DWORD *)(v5 + 4) - *(_DWORD *)(v5 + 32) + *(_DWORD *)(v5 + 20);
rcSrc2.left   = *(_DWORD *)(v5 + 4) - *(_DWORD *)(v5 + 32);
rcSrc2.top    = v13;
v15           = v13 + *(_DWORD *)(v5 + 24);
rcSrc2.bottom = v15;
rcSrc2.right  = v14;
```

- 这是唯一**显式用字段计算矩形大小**的地方：
  - `left = v5[4] - v5[32]`
  - `top = v5[8] - v5[36]`
  - `right = v5[4] - v5[32] + v5[20]`
  - `bottom = v5[8] - v5[36] + v5[24]`
- 即宽度 = `v5[20]`，高度 = `v5[24]`，原点 = `(v5[4]-v5[32], v5[8]-v5[36])`；
- 之后与 `v7+240` 求交，**最终大小被裁剪到显示区域内**。

### 7. 编码缓冲大小：`sub_10013B40`

```c
v25 = *(_DWORD *)(v5 + 20);                       // 宽
v26 = ((4 * v25) & 0x1FFFFFFF) + 3;
v27 = (char *)(v25 >> 3);
v28 = 4 * (v26 >> 2);
v29 = 4 * ((unsigned int)(v27 + 3) >> 2);
v32 = *(_DWORD *)(v5 + 24) * (v30 + v29) + 12;    // 缓冲大小 = 高 * (stride1 + stride2) + 12
```

- 这里计算的是**编码输出缓冲大小**，不是矩形大小；
- `v30/v29` 是两平面 stride，`v5+20` 宽、`v5+24` 高。

### 8. 退出时 1×1 RECT：`sub_100157C0`

```c
rc.left = 0; rc.top = 0; rc.right = 1; rc.bottom = 1;
sub_10011990(&rc);
```

- 退出时设置一个 1×1 矩形，用于通知/收尾。

---

## 三、总结：矩形大小在哪里“被设置”

| 矩形 | 设置位置 | 大小来源 |
|---|---|---|
| 单矩形刷新 RECT | `sub_10021AC0` 复制 `this+0x30` | **外部写入 `this+0x30`**，未给出 |
| 多矩形脏区 | `sub_10020710` 三后端 | 驱动 / 共享内存 / 回调，均未给出 |
| 显示区域 | `a1+240` | **外部设置，未给出** |
| 编码头矩形 | `sub_100144D0` 的

---

### [47] USER · 2026-11-24T08:01:28.509Z · FINISHED

**用户：**

设置**输出的容器的矩形大小**的逻辑在哪里？结构体定义？

---

### [48] ASSISTANT · 2026-11-24T08:01:28.506Z · FINISHED

**助手：**

结合你给的三段代码，输出容器的矩形大小由两层决定：**每块矩形的尺寸**在 `sub_100144D0` 内按行计算，**输出容器本身的整体矩形**由 `sub_10013B40` 写入 `v8` 头字段。下面按证据说明。

---

## 一、输出容器结构体定义

### 1. 图像头结构（40 字节 `BITMAPINFOHEADER`）

`sub_100144D0` 中：

```c
v7 = *(_DWORD *)(a1 + 216);     // 输入/中间图像头
v8 = *(_DWORD *)(a1 + 220);     // 输出图像头

*(_WORD *)(v7 + 14) = 24;       // biBitCount
*(_DWORD *)(v7 + 16) = 0;       // biCompression = BI_RGB
*(_DWORD *)(v8 + 28) = 24;      // v8+28 的字段
CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240));
```

按标准 `BITMAPINFOHEADER` 布局：

| 偏移 | 字段 | 本例赋值 |
|---|---|---|
| `+0` | `biSize` | 40 |
| `+4` | `biWidth` | — |
| `+8` | `biHeight` | — |
| `+12` | `biPlanes`（WORD）+ `biBitCount`（WORD） | `v8+12` 被 `CopyRect` 当 RECT 写，说明这里不是标准头 |
| `+14` | `biBitCount` | `v7+14 = 24` |
| `+16` | `biCompression` | `v7+16 = 0` |
| `+20` | `biSizeImage` | — |
| `+28` | `biXPelsPerMeter`/`biYPelsPerMeter`/`biClrUsed` | `v8+28 = 24` |

**注意**：`CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240))` 把 `v8+12` 当 `RECT` 写 16 字节，说明 `v8` 不是纯 `BITMAPINFOHEADER`，而是“**自定义帧头 + RECT 区域**”：

```c
struct FrameHeader {
    DWORD  size;        // +0
    DWORD  width;       // +4
    DWORD  height;      // +8
    RECT   rcRegion;    // +12, CopyRect 写入
    DWORD  bpp;         // +28 = 24
    ...                 // +32 起其他字段
};
```

`v8+12` 的 RECT 就是**输出容器的矩形大小/位置**，由 `a1+240` 复制而来。`a1+240` 在 `sub_10013B40` 中作为裁剪边界使用：

```c
IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
```

因此 **`a1+240` / `v8+12` 就是输出容器矩形**，结构上是一个 `RECT`。

### 2. 区域链表节点（`sub_10013B40` 中 `i` 节点）

```c
v20 = i[2];   // left
rcSrc.top = i[3];   // top
v21 = i[4];         // right
v22 = i[5];         // bottom
rcSrc.left = v20;
rcSrc.right = v21;
rcSrc.bottom = v22;
```

节点布局：

```c
struct RegionNode {
    struct RegionNode *next;  // +0
    struct RegionNode *prev;  // +4
    LONG left;                // +8
    LONG top;                 // +12
    LONG right;               // +16
    LONG bottom;              // +20
};
```

`a5` 链表里每个节点的 `+8..+20` 就是一块输出容器的矩形。

### 3. `UpdateRects` 输出缓冲

```c
struct UpdateRects {
    DWORD count;
    RECT  rects[200];
}; // sizeof = 4 + 200*16 = 3204 = 0xC84
```

`sub_10020710` 的 `qmemcpy(lpOutBuffer, lpBaseAddress, 0xC84u)` 印证了这一点。

---

## 二、设置输出容器矩形大小的逻辑位置

### 1. 容器整体矩形：`sub_100144D0` 写 `v8+12`

```c
v8 = *(_DWORD *)(a1 + 220);
*(_DWORD *)(v8 + 28) = 24;
CopyRect((LPRECT)(v8 + 12), (const RECT *)(a1 + 240));
```

- **写入点**：`v8 + 12`，16 字节 `RECT`；
- **来源**：`a1 + 240` 处的 `RECT`；
- **时机**：`sub_10013B40` 成功后、进入逐块编码循环之前，每帧写一次。

这就是“输出容器矩形大小”的直接设置逻辑。`a1+240` 的更新在 `sub_10013B40` 开头：

```c
if ( !EqualRect(&rc1, (const RECT *)(v7 + 240)) || a3 != *(_DWORD *)(v7 + 256) )
{
    sub_100210B0();
    sub_100229A0();
    CopyRect((LPRECT)(v7 + 240), &rc1);   // ← a1+240 在这里被更新
    *(_DWORD *)(v7 + 256) = a3;
    ...
}
```

`rc1` 由 `sub_1000FF30(&rc1, &a3)` 填充，所以 **`a1+240` 的真正来源是 `sub_1000FF30`**（实现未给出）。

### 2. 每块矩形大小：`sub_100144D0` 逐行计算

```c
Src = 0;
if ( xLeft.bottom != xLeft.top )
{
    do
    {
        v27 = *(_DWORD *)(a1 + 204);
        v26 = (void *)(*(_DWORD *)(a1 + 216) + 40);
        v31[0] = 2365400;
        a3 = 2365348;
        if ( !sub_100214C0((int)&xLeft, v26, (int)v31, v13, (int)&Src, v27) )
            break;
        v32 = v31[0] + 40;   // 当前块编码后大小 + 40 字节头
        ...
        v13 += (unsigned int)Src;  // Src = 本块高度
    }
    while ( v13 < xLeft.bottom - xLeft.top );
}
```

- `xLeft` 来自 `v37` 链表节点：`xLeft.left = v9[2]; xLeft.top = v9[3]; xLeft.right = v9[4]; xLeft.bottom = v9[5];`
- 每块高度由 `sub_100214C0` 通过 `&Src` 输出，循环 `v13 += Src` 推进；
- 每块宽度就是 `xLeft.right - xLeft.left`，由 `sub_100214C0` 内部按行取 `*(a1+204)` 字节；
- `v31[0]` 是编码后字节数，`v32 = v31[0] + 40` 是“40 字节头 + 编码数据”的块大小。

**逐块矩形的坐标**由 `SetRect` 写入 `v8+32`：

```c
SetRect((LPRECT)(v8 + 32), xLeft.left, v13 + xLeft.top, xLeft.right, (int)v22 + xLeft.top + v13);
```

所以 `v8+32` 是“当前块矩形”，`v8+12` 是“整容器矩形”。

### 3. 容器缓冲大小：`sub_10013B40` 按格式计算

当 `v5` 有效且带 `v5[0]&2` 标志时：

```c
v32 = *(_DWORD *)(v5 + 24) * (v30 + v29) + 12;   // 总字节数
if ( *(_DWORD *)(this + 644) < v32 )
{
    *(_DWORD *)(this + 644) = v32;
    free(*(void **)(this + 640));
    v33 = malloc(*(_DWORD *)(this + 644));
    *(_DWORD *)(this + 640) = v33;
}
```

- `v30`、`v29` 是两平面 stride（由 `v5+16` 的 bit 决定 alpha/掩码布局）；
- `*(v5+24)` 是高度；
- `+12` 是 12 字节头；
- 分配结果存 `this+640`，大小记 `this+644`。

这是**容器像素缓冲大小**，不是矩形坐标。

---

## 三、逻辑位置总结

| 设置对象 | 位置 | 来源 | 结构 |
|---|---|---|---|
| 整容器矩形 | `sub_100144D0`：`CopyRect(v8+12, a1+240)` | `a1+240` | `RECT` |
| 整容器矩形上游 | `sub_10013B40`：`CopyRect(v7+240, &rc1)` | `sub_1000FF30(&rc1,&a3)` | `RECT` |
| 区域集合裁剪边界 | `sub_10013B40`：`IntersectRect(..., this+240, ...)` | `a1+240` | `RECT` |
| 区域链表节点矩形 | `sub_10013B40`：`rcSrc = {i[2],i[3],i[4],i[5]}` | `a5` 链表节点 | `RegionNode +8..+20` |
| 当前块矩形 | `sub_100144D0`：`SetRect(v8+32, ...)` | `xLeft` + `v13` | `RECT` |
| 每块高度 | `sub_100144D0`：`v13 += Src` | `sub_100214C0` 输出 `Src` | `DWORD` |
| 容器像素缓冲大小 | `sub_10013B40`：`v5+24 * (v30+v29) + 12` | `v5` 格式字段 | `DWORD` |
| 输出脏矩形数组 | `sub_10020710` / `sub_10021AC0` | `UpdateRects` | `count + RECT[]` |

---

## 四、缺少的信息

1. **`sub_1000FF30(&rc1, &a3)` 的实现**：它是 `a1+240` 的真正来源，决定“输出容器矩形”的初始值。没有它无法确认 `a1+240` 是屏幕、窗口还是采集区域。
2. **`v8` 的完整结构**：目前只从 `CopyRect(v8+12)`、`*(v8+28)=24`、`SetRect(v8+32)` 反推出 `+12` 是容器 RECT、`+32` 是块 RECT，但 `v8+0..+11`、`+44` 起是什么字段未给出。
3. **`sub_100214C0` 的实现**：它决定每块高度 `Src` 和每行字节数 `*(a1+204)`，是“每块矩形大小”的直接计算者。
4. **`a1+204`、`a1+216`、`a1+220`、`a1+240`、`a1+256` 的语义**：目前只能从用法推断 `a1+240` 是容器/裁剪 RECT、`a1+204` 是行字节数、`a1+216/220` 是输入/输出图像头指针。

**结论**：输出容器的整体矩形大小在 `sub_100144D0` 的 `CopyRect(v8+12, a1+240)` 设置，来源是 `a1+240`（由 `sub_10013B40` 开头通过 `sub_1000FF30` 更新）；每块矩形大小在 `sub_100144D0` 的逐行循环中由 `xLeft` 和 `sub_100214C0` 输出的 `Src` 决定，坐标写入 `v8+32`。结构体上，容器矩形是 `RECT`（`v8+12`），块矩形是 `RECT`（`v8+32`），区域链表节点是 `{next,prev,left,top,right,bottom}`。
