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

> 搜索：Windows 脏矩形 捕获 Hook 函数 BitBlt GetUpdateRect | GetUpdateRect hook 脏矩形 全屏 修改 | DwmGetWindowAttribute hook 脏矩形 来源 | 桌面复制 API 脏矩形 回调 hook

> 搜索：Hook GetUpdateRect 全屏 脏矩形 | Hook GetUpdateRgn 脏矩形 | Hook BitBlt 脏矩形 捕获 | IDXGIOutputDuplication GetFrameDirtyRects hook | Hook sub_10020710 脏矩形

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

> 搜索：GDI脏矩形 获取 GetUpdateRect GetClipBox 内存DC | CreateDIBSection dirty rect tracking hook BitBlt StretchBlt | GDI hook 脏矩形 InvalidateRect UpdateWindow BeginPaint | GetClipBox 内存DC 返回 无效 矩形

> 搜索：GDI 脏矩形 跟踪 hook BitBlt 内存DC CreateDIBSection | GetUpdateRect 内存DC 脏矩形 | CreateDIBSection 脏矩形 跟踪 hook | GetClipBox 脏矩形 内存DC | UpdateRects 结构体 脏矩形 GDI hook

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
