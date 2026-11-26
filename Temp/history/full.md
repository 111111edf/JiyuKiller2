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

<details><summary>思考</summary>

我们需要回答中文。任务：分析逻辑，并找出获取刷新区域的函数；如果缺少信息指出。需要根据给出三个函数。要识别获取刷新区域函数。主函数 sub_100157C0 循环捕获/编码? 其中调用 sub_10021AC0((LPRECT)&OutBuffer[4]); 和 sub_10021AC0(&v39); 原型给 BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst) { return CopyRect(lprcDst, this + 3); } 注意 this + 3 是 RECT 指针算术：this 是 RECT*，+3 偏移 3*sizeof(RECT)=48 bytes。它复制 this+3 到 dst。可能是获取刷新区域？还有 sub_100144D0 中遍历 v9 链表，xLeft 由 v9[2..5] 得到矩形，sub_10021990(&xLeft,&xLeft), sub_10010670, sub_100107E0 修改矩形？这些可能是获取脏矩形/刷新区域。需要找“获取刷新区域的函数”。可能 sub_10021AC0 获取刷新区域（CopyRect from this+3）。但需要分析。

我们只有这些内容。主函数中：
if (*(a1+656)==0) {
  *OutBuffer=1;
  sub_10021AC0((LPRECT)&OutBuffer[4]);
  sub_100144D0(OutBuffer,0);
} else sub_10013870(a3,a2); 注意原型 sub_10013870(int this) 只有一个参数，但调用两个？反编译不一致？可能 __thiscall? 在 sub_100157C0 中 sub_10013870(a3,a2) 两个参数。给出的 sub_10013870 定义 void __thiscall sub_10013870(int this) 仅 this。可能不同重载/参数被忽略。它向队列/事件发送？ 

在循环中当 hHandle 事件：
if (*(a1+656)) sub_10013870(v21,v23); else { Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0); } v27=1; ++v25; TickCount=GetTickCount();
这里 Src=1 然后 sub_10021AC0(&v39) 获取区域到 v39？但之后 sub_100144D0(&Src,0)，不是 &v39。有点怪：sub_10021AC0(&v39) 可能填充全局/对象？ 原型 this 是 RECT*，lprcDst 是输出。调用 sub_10021AC0(&v39) 只传一个参数？反编译可能 __thiscall this=&v39, lprcDst 是寄存器/栈? 实际调用 sub_10021AC0((LPRECT)&OutBuffer[4]) 也是只显示一个参数，但函数需要 this 和 lprcDst。可能这是 __thiscall，调用者 ecx=this, 参数 lprcDst。ID A 反编译显示 sub_10021AC0((LPRECT)&OutBuffer[4]) 可能 ecx 是某对象？ 不，函数原型 const RECT *this, LPRECT lprcDst，调用应 sub_10021AC0((const RECT*)something, &OutBuffer[4])。显示只有一个参数说明 maybe this 是隐含 ecx，由前一指令设置，未显示。所以不能确定。

sub_10021AC0 复制 this+3 到 lprcDst，即从某个对象偏移 +48 的 RECT 复制出来。它就是“获取刷新区域”的候选，返回 CopyRect 结果。名字未知。它从 this+3 的 RECT 读取。

sub_100144D0 是编码/发送帧函数，内部从链表 v37 取矩形，每个节点 v9[2..5] 组成 xLeft，然后 sub_10021990(&xLeft,&xLeft); sub_10010670(&xLeft); sub_100107E0(&xLeft); 这些可能对脏矩形做处理（合并/裁剪/获取）。然后逐行编码。因此“获取刷新区域”的函数可能是 sub_10021990 / sub_10010670 / sub_100107E0 之一？ 需要推断。

用户问“找出获取刷新区域的函数”。可能期待 sub_10021AC0，因为它就是 CopyRect 获取刷新区域。需要分析逻辑并指出缺少信息。需要谨慎：从代码看 sub_10021AC0 明确是 CopyRect(lprcDst, this+3)，即从对象偏移 0x30 处复制 RECT 到目标，属于读取/获取刷新区域（dirty rect）。但无法确认 this 指向什么；另外 sub_100144D0 中 xLeft 来源是链表节点，可能是另一套刷新区域。缺少结构体定义、调用约定和 sub_10021990/10010670/100107E0 实现，不能完全断定哪个是最终“刷新区域获取”。

需要组织回答：
1. 主函数逻辑：
- 获取当前线程桌面 hObj=GetThreadDesktop。
- 初始化/检查 sub_1000E9A0 / sub_1000EBE0。
- 从 a1 偏移 424/428/432 取三个 HANDLE：Handles, hHandle, hEvent，sub_10020930 取 v32。
- 根据 a1+656 分支：0 时构造 OutBuffer[0]=1，调用 sub_10021AC0 获取一个 RECT 到 OutBuffer+4，再 sub_100144D0(OutBuffer,0) 处理/编码；非0时 sub_10013870 走另一路径（队列/事件）。
- 帧率控制：a1+212 作为 fps? v26=1000/v10，WaitForMultipleObjects 等待 4 个句柄，超时 a1+232；根据 tick 睡眠补偿。
- 等待句柄：0 主退出? 1 hHandle 捕获/刷新事件；2? hEvent；3? v32。事件 hHandle 触发时 ResetEvent，再根据 656 分支处理，v27=1，计数++。
- hEvent 触发时 EnterCriticalSection(a1+324)，sub_10012480，sub_10011F80 初始化 H264? 若失败输出 "InitialThreadProc InitH264 Failed!"；成功 Leave，重置统计。
- 超时 258 且 a1+436 时 sub_100208E0；否则 sub_1000FE30 取 v16，memset OutBuffer，sub_10020710(OutBuffer) 获取数据? 若成功根据 656 调 sub_10014DB0 或 sub_100144D0；否则超时后再次获取 v18 并编码/处理，sub_1000FFE0，v27=0。
- 最后 v28==2 或 v32 信号 reset。退出时若 656==0 设置 rc 1x1 调 sub_10011990；计算 fps 输出调试；sub_1002FDC0；sub_1000EAB0(hObj)。

2. sub_100144D0 逻辑：
- 如果 a1+264 >=100 转 sub_100141B0。
- sub_10012EF0(&v36) 取链表/容器，v37 尾? 遍历 v37。
- 若 sub_10013B40(Src,a3,0,&v36) 成功：复制 a1+484 数据到 a1+216，大小 sub_10021A10(a1+484)。根据 sub_1000ECA0(a1+440)-4 <=3 分支设置头：word at +14=24, dword +16=0；a1+220 的 +28=24，CopyRect(a1+220+12, a1+240)。然后遍历链表 v9 从 *v37 到 v37。对每个节点，取 v9[2] left, v9[3] top, v9[4] right, v9[5] bottom 组成 xLeft。调用 sub_10021990(&xLeft,&xLeft); sub_10010670(&xLeft); sub_100107E0(&xLeft); 这很可能对矩形进行坐标转换/裁剪/合并。然后按行 v13 从 0 到 bottom-top 编码：sub_100214C0 获取一行数据，memcpy 头，EncodeToJPEGBuffer，调用虚函数发送，设置 v8 等，SetRect(v8+32, xLeft.left, v13+xLeft.top, xLeft.right, Src+xLeft.top+v13)，sub_1000FF90 发送。累计统计。遍历下一个节点。
- 最后 sub_10012F10(v28)。

3. 获取刷新区域函数：
- 明确可见：sub_10021AC0 是 RECT 拷贝函数：CopyRect(lprcDst, this+3)，从对象偏移 +0x30 的 RECT 复制到输出，可视为“读取/获取刷新区域”的封装。调用点：sub_100157C0 中 OutBuffer+4 和 v39。
- 另一个来源：sub_100144D0 中从链表节点 v9[2..5] 直接构造 xLeft（left=v9[2], top=v9[3], right=v9[4], bottom=v9[5]），这是实际编码使用的刷新/脏矩形集合。之后 sub_10021990/sub_10010670/sub_100107E0 可能进一步处理区域，但没有实现无法确定哪个是“获取”。
- sub_10013870 不获取刷新区域，它根据 a1+660 分支：若非0，进入临界区 a1+140，分配 0x10 结构并 sub_100133F0，SetEvent(a1+168)；否则调用 sub_1000FF90(v3,v4,1) 或虚函数 +16。它是通知/提交刷新，不是获取。
- sub_10021AC0 原型: BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst) { return CopyRect(lprcDst, this + 3); }。注意 this+3 是 RECT* 算术，偏移 3*sizeof(RECT)=48 (0x30)。返回 CopyRect 的 BOOL。它需要 this 对象指针（隐含 ecx）和输出 lprcDst。如果 this 指向某个采集/编码对象，+0x30 处保存当前刷新区域。
- 缺少信息：a1 结构体布局、sub_10021AC0 的 this 来源（调用处未显示 ecx 赋值）、sub_10021990/10010670/100107E0 实现、sub_10013B40/100214C0/10020710 语义、sub_10013870 实际参数数量/调用约定。无法 100% 确认业务命名。若按代码证据，获取刷新区域的函数是 sub_10021AC0；若指编码循环中的脏矩形列表，则是从 v37/v9[2..5] 读取，并非单一函数，需要看 sub_10013B40 或 sub_10012EF0 返回的链表来源。

需要给出答案简洁但充分。可能用户要求“分析逻辑，并找出获取刷新区域的函数，如果缺少信息，请指出”。需要中文。可以列点。

还需要注意 sub_10021AC0 的 `this + 3` 类型：this 是 `const RECT *`，+3 是第三个 RECT，即偏移 48。CopyRect(lprcDst, this+3) 参数顺序：CopyRect(LPRECT lprcDst, const RECT *lprcSrc)。所以目标 lprcDst 得到 this+3。调用 sub_10021AC0((LPRECT)&OutBuffer[4]) 显示只有一个参数，因为 __thiscall 的 this 在 ecx，未显示。目标可能是 &OutBuffer[4] 作为 lprcDst，this 是隐含的某个对象。在 `sub_10021AC0(&v39);` 中 &v39 是 lprcDst，this 隐含。所以输出区域分别到 OutBuffer+4 和 v39。这符合“获取刷新区域到输出 RECT”。

但主函数中 `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);` 获取到 v39 后没有用 v39？可能 sub_10021AC0 修改的是 this 对象？不，CopyRect 目标 &v39。v39 未用于 sub_100144D0。可能反编译丢失 this 是 &v39? 若 __thiscall this=&v39, lprcDst 隐含? 函数定义是 this 和 lprcDst，所以 &v39 可能作为 this，lprcDst 是某全局? 调用显示一个参数可能因为 lprcDst 在栈/寄存器？ 需要小心。实际上 IDA 对 __thiscall 函数调用会显示 `sub_10021AC0(&v39)`，其中 &v39 是显式参数，ecx 是 this。函数有两个参数：this(ecx), lprcDst(栈)。所以 &v39 是 lprcDst，this 是 ecx。因此 v39 是输出。那为什么不用？可能 sub_100144D0 的第一个参数 &Src 是数据，不包含 v39。v39 可能只用于调试？ 也可能 sub_10021AC0 修改 this? 不。

`sub_100144D0(OutBuffer, 0)` 中 OutBuffer[0]=1，OutBuffer+4 是 RECT。所以 sub_100144D0 的第一个参数 a1(ecx) 是 OutBuffer? 原型 `int __userpurge sub_100144D0@<eax>(int a1@<ecx>, void *Src, int a3, char a4)` 有 a1 ecx, Src, a3, a4。调用 `sub_100144D0(OutBuffer,0)` 显示两个参数，可能 ecx=OutBuffer, Src=0, a3/a4 隐含? 不对。`sub_100144D0(OutBuffer, v16)` 显示两个。它使用 `*(int *)(a1+264)` 等，a1 是对象。OutBuffer 是栈缓冲区，作为对象？ OutBuffer[0]=1 是标志，OutBuffer+4 是 RECT。所以 sub_100144D0 的对象是 OutBuffer？ 这很奇怪，因为 a1+216 等指针在栈上未初始化。也许 `sub_100144D0` 的 a1 是 ecx，由前一条指令设置为全局/成员，不是 OutBuffer。调用 `sub_100144D0(OutBuffer,0)` 中 OutBuffer 是 Src 参数，a1 隐含 ecx 未显示。对，__userpurge @eax 第一个参数 a1@ecx 是隐含 ecx，IDA 可能不显示？ 实际调用显示 `sub_100144D0(OutBuffer, 0)` 可能是 Src=OutBuffer, a3=0，a1 在 ecx。所以 OutBuffer 是 Src 数据，不是对象。那 OutBuffer[0]=1, OutBuffer+4 是 RECT，正是传给 sub_100144D0 的 Src 数据（包含标志和刷新区域）。啊！这样 sub_10021AC0 的输出到 OutBuffer+4，作为 Src 传入 sub_100144D0。所以 sub_10021AC0 是获取刷新区域到缓冲区。调用 `sub_10021AC0((LPRECT)&OutBuffer[4])` 中 lprcDst=&OutBuffer[4]，this 隐含。很好。`sub_100144D0(OutBuffer, 0)` 的 Src=OutBuffer，a3=0。因此 sub_10021AC0 明确获取刷新区域到 OutBuffer+4。`Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);` 这里 Src=1 是标志，v39 是 RECT 紧跟 Src 后面（栈布局 Src at ebp-CD8, v39 at ebp-CD4，正好 Src+4）。所以 sub_10021AC0(&v39) 输出到 Src 后的 RECT，然后 sub_100144D0(&Src,0) 传入 Src 缓冲区（首 DWORD 标志 1 + RECT）。完美。因此获取刷新区域的函数就是 sub_10021AC0。它从 this+3 复制 RECT 到输出，this 是隐含对象。调用者构造一个“标志+RECT”的缓冲区给 sub_100144D0。

需要说明 sub_10021AC0 是获取刷新区域。它的 `this+3` 是对象中第4个 RECT（偏移 0x30）。`CopyRect(lprcDst, this+3)` 将源矩形复制到目标。调用点填充 OutBuffer[0]=1 后 `sub_10021AC0(&OutBuffer[4])`，以及 Src=1 后 `sub_10021AC0(&v39)`（v39 紧接 Src，即 Src+4）。这构成 sub_100144D0 的输入：DWORD 标志 + RECT 刷新区域。

还要分析 sub_10013870 与获取刷新区域的关系：当 a1+656 非0 走另一路径，不调用 sub_10021AC0，而是 sub_10013870 通知/提交。它不是获取。

可以提到 sub_100144D0 中 `xLeft` 来自链表节点，是编码的矩形分块/脏矩形列表，可能由 sub_10013B40 填充。`sub_10013B40(Src,a3,0,&v36)` 可能根据 Src 中的标志和 RECT 获取要编码的脏矩形列表；但实现缺失，不能确认。`sub_10021990` 等可能调整矩形。

需要回答“如果缺少信息，请指出”：需要 a1 结构体、sub_10021AC0 的 this 对象布局、sub_10013B40/10021990/10010670/100107E0 实现、sub_10013870 调用约定、sub_10020710/100214C0 语义。无法确认刷新区域最终合并策略和 this+3 的字段名。

要避免过度断言。可给出结论：按现有代码，获取刷新区域的封装函数是 `sub_10021AC0`；实际编码循环中使用的矩形来自 `sub_100144D0` 遍历的链表节点 `v9[2..5]`，其来源需看 `sub_10013B40`/`sub_10012EF0`，缺少实现不能定名。若用户问“获取刷新区域的函数”单数，答案 sub_10021AC0。

需要包括函数签名解释：`BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst) { return CopyRect(lprcDst, this + 3); }`。`this+3` 偏移 0x30。返回 CopyRect 结果。`CopyRect` 返回 BOOL 表示成功。它不分配/计算，只复制已存在的刷新区域。

可以画数据流：主循环事件 hHandle -> ResetEvent -> 若 656==0：`Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);`。`sub_100144D0` 接收 Src 缓冲区，调用 `sub_10013B40(Src,a3,0,&v36)` 解析/获取矩形列表，然后编码发送。初始化时类似：`OutBuffer[0]=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0);`。所以 `sub_10021AC0` 负责把对象中的刷新 RECT 填入缓冲区；`sub_100144D0` 负责按该区域编码/发送。

需要提及 `sub_10013870` 分支不获取：它根据 `this+660` 决定进入临界区、分配 0x10 节点、`sub_100133F0`、`SetEvent(this+168)`，或调用 `sub_1000FF90`/虚函数。它是事件通知/提交刷新。

需要回答中文。最终长度中等。提供“缺少信息”列表。

注意：用户给的文件名包含 "int __usercall sub_100157C0@eax(int a1@ecx,.txt" 和第二个。需要引用函数名。要清晰。

可以包括“刷新区域”可能指 dirty rect。`sub_10021AC0` 名字未知，但逻辑是 GetUpdateRect/GetDirtyRect 类似。不要命名业务函数。

需要提及 `sub_10021AC0` 的调用约定是 __thiscall，所以调用显示只有一个显式参数，this 在 ecx 中，可能由调用点前文设置。缺少该 ecx 来源，不能确定 this 指向哪个对象。但根据主函数 a1 对象，this 可能是 a1 的某成员/全局。需要指出。

还要说明 `sub_100144D0` 中 xLeft 的构造：
```
v11=v9[4]; v12=v9[2]; xLeft.top=v9[3]; xLeft.right=v11; xLeft.left=v12; xLeft.bottom=v9[5];
```
即节点偏移 +8 left, +0xC top, +0x10 right, +0x14 bottom。之后 `sub_10021990(&xLeft,&xLeft); sub_10010670(&xLeft); sub_100107E0(&xLeft);` 可能对区域做变换/裁剪。编码按行。因此如果“刷新区域”指最终编码矩形，则来源不是 sub_10021AC0 单独，而是链表节点；链表由 `sub_10013B40` 根据传入 Src 填充。需要 sub_10013B40 实现确认。

可以给结论分两级：
- 获取“当前刷新 RECT”的封装：`sub_10021AC0`（确定）。
- 获取“待编码矩形列表/分块”的入口：`sub_100144D0` 内遍历 `v37`，节点字段 `v9[2..5]`；其列表由 `sub_10012EF0(&v36)` 和 `sub_10013B40(...)` 产生。无法从给出代码确定 `sub_10013B40` 是否就是最终获取刷新区域列表的函数，但它是关键候选/上游。

需要可能提到 `sub_10013B40(Src,(void*)a3,0,(int)&v36)` 是解析 Src 中的标志+RECT 并生成链表，可能是真正的“获取刷新区域”列表函数。但名字未知。若用户要“函数”，`sub_10021AC0` 是获取 RECT。`sub_10013B40` 可能是根据输入区域计算分块列表。缺少实现无法定名。

要确保“如果缺少信息，请指出”明确。可列：
- `a1` 结构体成员偏移（+424/+428/+432/+656/+212/+232/+416/+436/+484/+216/+220/+240/+264/+440/+660/+664/+672/+676）含义；
- `sub_10021AC0` 的 this 来源/对象类型；
- `sub_10013B40`、`sub_10021990`、`sub_10010670`、`sub_100107E0`、`sub_100214C0`、`sub_10020710` 实现；
- `sub_10013870` 原型与调用参数不一致；
- 无法确认刷新区域是否合并/裁剪及最终坐标。

需要以“分析逻辑”开头。最终回答可以有条理。

需要提及 `WaitForMultipleObjects` 索引：Handles数组 [0]=a1+424, [1]=a1+428, [2]=sub_10020930(), [3]=a1+432? 实际 `Handles` 是第一个，`hHandle` 第二个，`v32` 第三个，`hEvent` 第四个。WaitForMultipleObjects(4,&Handles,...)。所以 v14 返回值：0..3 信号，258 超时。分支：
- `if (!v14 || !WaitForSingleObject(Handles,0)) break;` 如果索引0或Handles有信号退出循环。
- `if (v28==1 || !WaitForSingleObject(hHandle,0))` 处理 hHandle（索引1）。
- else `if (v28 !=3 && WaitForSingleObject(hEvent,0)) goto LABEL_28;` 所以如果 v28==3 或 hEvent 有信号，处理 hEvent。v32 索引2在 LABEL_46 reset。大致。
不用太细。

需要提及 `sub_1000E9A0` / `sub_1000EBE0` 可能是桌面/窗口站检查。`hObj=GetThreadDesktop` 最后 `sub_1000EAB0(hObj)` 恢复? 不展开。

需要避免“刷新区域”与“帧率”混淆。

最终回答长度 desired oververbosity 5，中文。可以包括代码片段引用。

需要输出为最终。

</details>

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

<details><summary>思考</summary>

用户想要修改这段代码，使得脏矩形变成全屏，或者干掉得出脏矩形的"依据"。需要分析 sub_10013B40 中脏矩形的来源。

让我仔细分析 sub_10013B40 的逻辑。

函数签名：
```c
int __thiscall sub_10013B40(int this, char *Src, int a3, char *left, LONG *a5)
```

参数：
- this：对象指针
- Src：脏矩形数据结构，`*(DWORD*)Src` 是矩形数量，`Src+4` 开始是 RECT 数组
- a3：另一个参数（可能是某个结构或标志）
- left：可能是一个标志/指针
- a5：输出链表/容器

关键部分：

1. `if ( !*(_DWORD *)Src ) goto LABEL_37;` — 如果脏矩形数量为 0，跳过

2. `if ( !sub_1000FF30(&rc1, &a3) ) return 0;` — 获取某个矩形到 rc1，并修改 a3

3. 比较 rc1 与 `*(v7+240)`（当前帧尺寸矩形）以及 a3 与 `*(v7+256)`。如果不同，则重新初始化：
   - `sub_100210B0(); sub_100229A0(); CopyRect(v7+240, &rc1); v8 = a3 <= 8; *(v7+256)=a3; if (!v8) return 0;`
   - 如果 left 非空，初始化 H264；否则拷贝数据
   - 如果相同，跳到 LABEL_12

4. LABEL_12：`sub_10023E70(v7+620);` 然后遍历 Src 中的矩形：
```c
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
这里把每个脏矩形与屏幕矩形 `this+240` 求交集，然后 `sub_10024010(&rcDst)` 把这个交集加入某个集合（很可能是区域收集）。

5. 如果 `!left && v5 && (*(BYTE*)v5 & 3)!=0 && (*(BYTE*)(v5+16)&7)!=0`，则从 v5 结构再算一个矩形 `rcSrc2`，同样 IntersectRect 后 `sub_10024010(&rcDst)`。

6. `sub_10023F70(&rc);` — 取出合并后的区域/边界矩形到 rc

7. `if ( sub_100219E0(&rc) >= 0x2000u )` — 如果区域面积 >= 0x2000 (8192)：
   - `sub_10024170(a5);` — 直接使用 a5
   否则：
   - 创建新节点插入链表

8. 然后遍历 a5 链表中的每个矩形，`sub_10022D20(v7+440, &rcSrc);`

9. LABEL_37 及后续：处理 v5（a3）中的数据，可能是编码数据。

所以脏矩形的"依据"主要来自：
- `Src` 中的 RECT 数组（`*(DWORD*)Src` 个矩形，从 `Src+4` 开始）
- `v5`（即 a3）结构的某个矩形（当条件满足时）
- `sub_1000FF30(&rc1, &a3)` 获得的 rc1（尺寸变化时）

关键函数：
- `sub_10024010(&rcDst)` — 把矩形加入区域集合（很可能是 `CombineRgn` 之类的）
- `sub_10023F70(&rc)` — 从区域集合获取边界矩形
- `sub_10023E70(v7+620)` — 重置区域集合
- `sub_100219E0(&rc)` — 计算面积

要把脏矩形改为全屏，有几个切入点：

**方案 A：修改 Src 的矩形数组**，但这需要知道 Src 的结构，且是外部传入的。

**方案 B：在求交集后不调用 sub_10024010，而是直接把整个屏幕矩形加入区域集合。**

最简洁的修改点是第 4 步的循环：
```c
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

改成：
```c
v11 = 0;
if ( *(_DWORD *)Src )
{
  v12 = (const RECT *)(Src + 4);
  do
  {
    // 直接使用全屏
    CopyRect(&rcDst, (const RECT *)(this + 240));
    sub_10024010(&rcDst);
    ++v11;
    ++v12;
  }
  while ( v11 < *(_DWORD *)Src );
  v7 = this;
}
```

或者更彻底，去掉循环，直接：
```c
sub_10024010((const RECT *)(this + 240));
```
但要注意 `sub_10024010` 的参数类型，它接受一个 RECT*。

实际上，更好的是**只添加一次全屏矩形**，而不是循环添加多次（避免重复添加）。但重复添加应该无害（区域合并）。

再看下面的 v5 矩形处理，也应该跳过或改成全屏。如果已经加了全屏，再加就重复了。

实际上最干净的方案是：在 LABEL_12 处，不遍历 Src，而是直接：
```c
sub_10024010((const RECT *)(v7 + 240));
```
但要确保 `sub_10023E70(v7+620)` 已调用（重置区域）。

不过要注意 `sub_10024010` 可能是 `CombineRgn(hRgn, hRgn, ..., RGN_OR)` 的封装，参数可能是一个 RECT，内部转换。从代码看 `sub_10024010(&rcDst)` 传的是 RECT*，所以它接受 RECT。

所以修改方案：

**方案 1：把 IntersectRect 改为 CopyRect（针对屏幕矩形）**

在循环中，把：
```c
IntersectRect(&rcDst, (const RECT *)(this + 240), v12);
```
改为：
```c
CopyRect(&rcDst, (const RECT *)(this + 240));
```
这样每个脏矩形都变成全屏，加入区域后区域就是全屏。但循环次数不变，仍可能有多次添加，无害。

**方案 2：跳过脏矩形来源，直接添加全屏一次**

把整个 `if ( *(_DWORD *)Src ) { ... }` 块替换为：
```c
CopyRect(&rcDst, (const RECT *)(this + 240));
sub_10024010(&rcDst);
```
并且把下面 v5 的条件块也去掉或改为不添加。

但要注意 `v7 = this;` 这行是在块内设置的，如果去掉块，v7 可能还是原来的值（v7 初始化为 this，中间只有 LABEL_12 前可能变化？看代码 v7 = this 在开头，之后在块内又 v7 = this，所以去掉不影响）。

实际上 v7 在开头 `v7 = this;`，然后 LABEL_12 前有 `v7 = this;` 在块内。如果去掉块，v7 仍是 this，没问题。

**方案 3：修改脏矩形源头 Src 的生成处**，但 Src 是参数传入，需要找到调用者。这超出当前函数。

用户说"干掉得出脏矩形的'依据'"，指的是让 Src 中的矩形或 v5 中的矩形不再作为依据。

最直接的修改点就是这段：
```c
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

改为全屏：
```c
{
  CopyRect(&rcDst, (const RECT *)(this + 240));
  sub_10024010(&rcDst);
  v7 = this;
}
```

还有下面 v5 的条件块：
```c
if ( !left && v5 && (*(_BYTE *)v5 & 3) != 0 && (*(_BYTE *)(v5 + 16) & 7) != 0 )
{
  ...
  IntersectRect(&rcDst, (const RECT *)(v7 + 240), &rcSrc2);
  sub_10024010(&rcDst);
}
```
这个也是脏矩形来源，如果已经加了全屏，再加也是全屏，但为了干净可以去掉（或者保留，因为 IntersectRect 全屏与全屏交集还是全屏）。

**注意**：`this + 240` 是当前帧的矩形（屏幕/窗口），`*(DWORD*)(this+256)` 可能是宽度或格式。全屏矩形就是 `this+240`。

所以核心修改：

```c
// 原代码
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

替换为：

```c
// 改为全屏
CopyRect(&rcDst, (const RECT *)(this + 240));
sub_10024010(&rcDst);
v7 = this;
```

同时，下面 v5 的脏矩形块可以保留或删除。如果保留，`IntersectRect(&rcDst, this+240, &rcSrc2)` 得到的是 rcSrc2 与全屏的交集，仍可能不是全屏（如果 rcSrc2 比全屏小）。这会导致最终区域是"全屏 ∪ rcSrc2∩全屏 = 全屏"，因为前面已经添加了全屏。但为了绝对干净，建议也跳过或改成全屏。

不过注意 `sub_10023F70(&rc)` 取的是区域边界，如果区域已经包含全屏，边界就是全屏。所以后面 v5 块添加的矩形不影响最终边界。

所以**最小修改**：只改 Src 循环那段即可。

但还有一个问题：`sub_100219E0(&rc) >= 0x2000u` 这个判断，全屏面积肯定 >= 0x2000（除非窗口极小），所以会走 `sub_10024170(a5)` 分支，直接使用 a5。这改变了原来的分支行为（原来可能走创建新节点的分支）。这应该没问题，因为全屏就是要整个发送。

不过要确认 `sub_10024170(a5)` 和 `sub_10012FB0` 新节点分支的差异。前者可能是"直接使用 a5 中已有的链表"，后者是"新建节点插入"。如果全屏走 a5 分支，a5 中的链表需要已经包含全屏矩形。看后面的循环：
```c
for ( i = *(_DWORD **)v16[1]; ; i = (_DWORD *)*i )
{
  ...
  rcSrc.top = i[3]; rcSrc.left = i[2]; rcSrc.right = i[4]; rcSrc.bottom = i[5];
  sub_10022D20(v7 + 440, &rcSrc);
}
```
这里遍历 a5 的链表，每个节点有 left/top/right/bottom（偏移 2,3,4,5）。这些矩形被 `sub_10022D20` 使用（可能是添加到输出区域或绘制）。

所以 a5 链表中的矩形就是最终编码的矩形列表。`sub_10024170(a5)` 可能把区域集合 `v7+620` 中的矩形转移到 a5 链表，或者 a5 本来就是某个预填充的链表。

`sub_10012FB0` 是在 a5 链表中插入新节点。

所以如果走 `sub_10024170(a5)`，a5 需要已经包含全屏矩形。但我们不知道 `sub_10024170` 的实现。如果它是"从区域集合 v7+620 复制矩形到 a5"，那没问题。如果它只是重置 a5，然后依赖后续？需要分析。

从代码结构看：
- `sub_10023E70(v7+620)` — 重置区域集合
- `sub_10024010(&rcDst)` — 把矩形加入区域集合
- `sub_10023F70(&rc)` — 从区域集合获取边界矩形 rc
- `sub_100219E0(&rc)` — 计算 rc 面积
- 如果面积 >= 0x2000：`sub_10024170(a5)` — 可能把区域集合的矩形列表化到 a5
- 否则：在 a5 中插入新节点，节点矩形是 rc

所以 `sub_10024170(a5)` 很可能是把 `v7+620` 区域中的矩形提取到 a5 链表。如果区域是全屏，a5 就得到全屏矩形。这样后续遍历 a5 就是全屏。逻辑自洽。

所以**最小修改方案**就是替换 Src 循环那段。

但用户说"或（并）干掉得出脏矩形的'依据'"。如果只是改这一处，Src 中的脏矩形仍然存在（只是不用了）。如果要彻底干掉，需要找到谁生成 Src。这需要看调用 sub_10013B40 的地方。

调用点：在 `sub_100144D0` 中：
```c
if ( sub_10013B40(Src, (void *)a3, 0, (int)&v36) )
```
这里 Src 是 `sub_100144D0` 的第一个参数，即来自 `sub_100157C0` 中的 `OutBuffer` 或 `Src` 变量。而 `OutBuffer` 的内容来自 `sub_10020710(OutBuffer)` 或 `sub_10021AC0(&OutBuffer[4])`。

在 `sub_100157C0` 中：
- `sub_10021AC0(&OutBuffer[4])` 把刷新 RECT 复制到 OutBuffer+4，OutBuffer[0]=1（矩形数量？）。所以 Src[0]=1，Src+4 是那个 RECT。
- `sub_10020710(OutBuffer)` 可能是获取屏幕变化区域的函数，填充 OutBuffer（数量+矩形数组）。

所以脏矩形的最终来源是：
1. `sub_10021AC0` — 从对象 this+0x30 复制一个 RECT（可能是窗口刷新区域）
2. `sub_10020710(OutBuffer)` — 获取变化区域

如果要"干掉依据"，需要修改 `sub_10021AC0`（让它返回全屏）和 `sub_10020710`（让它返回全屏）。但 `sub_10021AC0` 是简单的 CopyRect，不知道全屏矩形在哪。`sub_10020710` 实现未知。

所以更实际的是在 `sub_10013B40` 中忽略 Src 和 v5 的矩形，直接使用 `this+240`（全屏）。

但要注意：`this+240` 可能不是全屏，而是当前帧的矩形（可能是窗口矩形或屏幕矩形）。从 `CopyRect((LPRECT)(v7 + 240), &rc1)` 和 `IntersectRect(&rcDst, (const RECT *)(this + 240), v12)` 看，`this+240` 是用于裁剪的边界矩形，很可能就是屏幕/显示区域。如果它是全屏，那就对了。

用户说"替换脏矩形至全屏幕"，说明 `this+240` 就是全屏矩形（或至少是期望的全屏边界）。

所以修改方案明确。

现在写出具体的修改代码。需要给出修改前后的对比。

**修改点 1**：Src 脏矩形循环

原：
```c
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

改：
```c
  sub_10023E70(v7 + 620);
  v11 = 0;
  if ( *(_DWORD *)Src )
  {
    // 忽略脏矩形列表，直接使用全屏
    CopyRect(&rcDst, (const RECT *)(this + 240));
    sub_10024010(&rcDst);
    v7 = this;
  }
```

注意：如果 `*(DWORD*)Src == 0`，原来不加任何矩形（区域为空），后面 `sub_10023F70(&rc)` 得到空区域，面积 0 < 0x2000，走插入新节点分支。如果此时也强制全屏，可能改变行为。但通常 Src 非零（有脏矩形才调用）。为了保险，可以无条件添加全屏：

```c
  sub_10023E70(v7 + 620);
  CopyRect(&rcDst, (const RECT *)(this + 240));
  sub_10024010(&rcDst);
  v7 = this;
```

这样无论 Src 是否为空，都添加全屏。但原来 `if (!*(DWORD*)Src) goto LABEL_37;` 会在 Src 为空时跳过整个处理。如果 Src 为空，可能意味着没有变化，不应该编码全屏。所以保留 `if (*(DWORD*)Src)` 条件更安全。

**修改点 2**：v5 脏矩形块（可选，因为全屏已覆盖）

原：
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

可以整个删除，或者保留（因为全屏已经加入，交集不会超出全屏）。保留不会有害，但如果 `rcSrc2` 与全屏的交集小于全屏，区域已经是全屏（并集），所以边界仍全屏。保留即可，不影响。删除也可以。

**修改点 3**：`sub_10021AC0`（如果要干掉源头）

原：
```c
BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)
{
  return CopyRect(lprcDst, this + 3);
}
```
改为返回全屏？但不知道全屏在哪。`this+3` 是偏移 0x30 的 RECT，可能就是刷新区域。如果要全屏，需要知道全屏矩形。可以改为不复制（让 lprcDst 保持原值？不行，需要初始化）。

实际上 `sub_10021AC0` 在 `sub_100157C0` 中调用时，`OutBuffer[0]=1`，`&OutBuffer[4]` 是目标 RECT。如果让 `sub_10021AC0` 填全屏，需要知道全屏矩形。可能 `this` 对象（即 `a1`？）中有全屏矩形。但 `this+3`（偏移 0x30）就是那个 RECT。如果它就是窗口矩形（可能小于全屏），那需要找屏幕尺寸。

从 `sub_10013B40` 看，`this+240` 是边界矩形，被用作全屏裁剪。所以 `a1+240` 可能是全屏矩形。而 `sub_10021AC0` 的 this 是 `a1`（因为 `sub_10021AC0(&OutBuffer[4])` 时 ecx 应该是 a1，但函数签名是 `__thiscall(const RECT *this, ...)`，this 是第一个参数？实际反编译可能 ecx 是 a1）。

看 `sub_100157C0`：
```c
sub_10021AC0((LPRECT)&OutBuffer[4]);
```
没有显式传 this，所以 ecx 是某个全局或 a1。如果 ecx 是 a1，那么 `this+3` = `a1 + 0x30`，而全屏是 `a1 + 240 = a1 + 0xF0`。所以 `sub_10021AC0` 取的不是全屏。

如果想让 `sub_10021AC0` 返回全屏，可以改为 `CopyRect(lprcDst, (const RECT*)((char*)this + 240 - 0x30))` 太 hacky。

更实际的是保持 `sub_10021AC0` 不变，在 `sub_10013B40` 中忽略它。

所以结论：修改 `sub_10013B40` 的 Src 循环，直接用 `this+240` 全屏。

**但还要注意**：`sub_10013B40` 开头有：
```c
if ( !*(_DWORD *)Src )
    goto LABEL_37;
```
如果 Src 为空直接跳到 LABEL_37，不会添加任何脏矩形。如果希望即使 Src 为空也全屏，需要改这里。但通常 Src 为空表示无变化，不应编码。保留。

另外 `sub_1000FF30(&rc1, &a3)` 可能获取某种尺寸信息，与脏矩形无关，保留。

**最终建议修改**：

```c
LABEL_12:
  sub_10023E70(v7 + 620);
  v11 = 0;
  if ( *(_DWORD *)Src )
  {
    // === 修改开始：忽略脏矩形列表，强制全屏 ===
    CopyRect(&rcDst, (const RECT *)(this + 240));
    sub_10024010(&rcDst);
    // === 修改结束 ===
    v7 = this;
  }
```

如果还想干掉 v5 的脏矩形依据，可以把那个 `if` 块整段删除或注释掉。但保留也无妨。

另外，`sub_100219E0(&rc) >= 0x2000u` 判断后走 `sub_10024170(a5)`，如果 `sub_10024170` 不是从区域集合提取矩形而是别的，可能有问题。但从命名和上下文看，它应该是把区域转成矩形列表存入 a5。如果全屏面积一定 >= 0x2000（屏幕大于 90x90），会走这个分支。如果屏幕很小（< 0x2000 像素），会走插入节点分支，也是全屏 rc（因为区域就是全屏，rc 是全屏边界）。所以两种情况都 OK。

还有一点：`sub_10023F70(&rc)` 获取的区域边界 rc，如果区域全屏，rc 就是全屏。所以即使走插入分支，插入的也是全屏。

**总结修改**：

1. 在 `sub_10013B40` 中，把 Src 循环改为直接添加 `this+240` 全屏。
2. 可选：删除 v5 的脏矩形块。
3. 可选：如果 `sub_10021AC0` 或 `sub_10020710` 是脏矩形源头，可以修改它们，但需要更多信息。

**缺少信息**：
- `sub_10024010`、`sub_10023F70`、`sub_10023E70`、`sub_10024170`、`sub_100219E0` 的具体实现，确认区域操作的语义。
- `this+240` 是否确实是全屏矩形（还是窗口矩形）。从 `sub_10022D20(v7+440, (RECT*)(v7+240))` 和 `IntersectRect(..., this+240, ...)` 看，它是用于裁剪的边界，很可能是屏幕/显示区域。
- `sub_1000FF30(&rc1, &a3)` 的作用，它修改 a3，可能影响后续编码格式。
- `a5` 链表的初始内容，以及 `sub_10024170` 是否清空/填充它。

给出修改代码和解释。

</details>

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

<details><summary>思考</summary>

用户问的是如果用 hook 方式替换脏矩形为全屏，需要 hook 什么函数。需要结合前面分析的三个函数：sub_100157C0（主循环）、sub_100144D0（编码入口）、sub_10013B40（脏矩形处理）。

Hook 的思路是：不修改原始二进制，通过 inline hook / IAT hook / detour 拦截关键函数，在调用前后修改参数或返回值。

需要分析各个候选 hook 点的可行性：

1. **Hook sub_10021AC0**（获取刷新 RECT）— 最小侵入
   - 原型：`BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)`
   - 它把 `this+3`（偏移 0x30）的 RECT 复制到 `lprcDst`
   - Hook 后：先调原函数，然后用全屏 RECT 覆盖 `lprcDst`
   - 问题：`this` 是全屏 RECT 的来源对象，但我们不知道全屏是什么。不过 `sub_100157C0` 里 `OutBuffer[4]` 是输出，我们可以在 hook 里直接写全屏。
   - 但注意：`sub_10021AC0` 被调用时，`this` 指针是 `(LPRECT)&OutBuffer[4]` 的 this？不对，函数签名是 `__thiscall`，`this` 是 `const RECT*`，`lprcDst` 是输出。调用点 `sub_10021AC0((LPRECT)&OutBuffer[4])`，这里只有 1 个参数，说明 `ecx` 是 this，`lprcDst` 是栈参数？看调用 `sub_10021AC0((LPRECT)&OutBuffer[4]);` 只有 1 个参数，但函数签名有 2 个参数（this + lprcDst）。反编译可能把 this 和第一个参数合并了。实际调用应该是 `sub_10021AC0(&v39)` 其中 this 在 ecx。需要确认。
   - 从 `sub_100144D0` 内 `sub_10021AC0(&v39);` 也是 1 个参数。所以 this 在 ecx，lprcDst 在栈。Hook 时需要注意 thiscall。

2. **Hook sub_10013B40**（脏矩形处理核心）— 最彻底
   - 原型：`int __thiscall sub_10013B40(int this, char *Src, int a3, char *left, LONG *a5)`
   - 进入函数后，在 `LABEL_12` 处把 `Src` 的脏矩形循环替换成全屏。
   - Hook 方式：在函数入口处（或某条指令处）跳转，先修改 `Src` 指向的缓冲区，让 `*(DWORD*)Src = 1` 且 `Src+4` 是一个全屏 RECT，然后调原函数。
   - 问题：`Src` 是调用方提供的缓冲区，可能大小不够（原缓冲区可能只放了 1 个 RECT，`OutBuffer[3204]` 足够大，`Src` 指向 `OutBuffer` 首 DWORD 是标志，后面是 RECT，够放）。但 `sub_10013B40` 只读 `*(DWORD*)Src` 和 `Src+4` 起的 RECT 数组，不会越界写。所以可以安全地在 `Src+4` 写全屏 RECT，前提是缓冲区至少有 `4 + sizeof(RECT)` 字节。`OutBuffer[3204]` 足够；`v39` 是 `tagRECT` 也够。但 `Src` 也可能来自 `sub_10020710(OutBuffer)`，OutBuffer 也是 3204 字节，够。
   - 更稳妥：Hook `sub_10013B40` 的 `LABEL_12` 处，直接跳过循环。但 inline hook 中间地址较难。推荐 hook 函数入口，改 `Src` 内容后再跳回。
   - 但注意 `sub_10013B40` 的第一个参数 `this` 在 ecx，`Src` 在栈。`__thiscall` 的栈参数从 `[esp+4]` 开始（call 后）。写 hook 时要小心。

3. **Hook sub_100144D0**（编码入口）— 次选
   - 原型：`int __userpurge sub_100144D0@<eax>(int a1@<ecx>, void *Src, int a3, char a4)`
   - `Src` 首 DWORD 是数量，后面是 RECT 数组。Hook 后修改 `Src` 内容为全屏，然后调原函数。
   - 但 `sub_100144D0` 内部先判断 `*(a1+264) >= 100` 走另一分支；正常路径调 `sub_10013B40(Src, a3, 0, &v36)`，其中 `Src` 就是这里传入的。所以 hook `sub_100144D0` 等于在更上游改 `Src`，但 `sub_10013B40` 里的 `a3`（第二参）也会贡献脏矩形，hook `sub_100144D0` 无法干掉 `a3` 的依据。除非同时改 `a3` 或 hook `sub_10013B40`。

4. **Hook sub_10020710**（获取变化数据）— 未知，风险高
   - 实现未给出，它把数据写到 `OutBuffer`，`OutBuffer` 首 DWORD 可能是标志/数量，后面是 RECT 列表。如果能 hook 它，让它输出全屏，但格式未知，风险大。

5. **Hook sub_10021AC0 和 sub_10013B40 组合**
   - `sub_10021AC0` 处理事件触发时的刷新区域；`sub_10020710` 处理轮询时的变化数据。`sub_10013B40` 是两者共同的汇聚点，hook 它最全面。

**推荐方案：Hook `sub_10013B40` 入口**

理由：
- 它是 `sub_100144D0` 里唯一调用脏矩形处理的地方（`sub_100141B0` 分支除外）。
- `sub_100144D0` 里的 `Src`（来自 `sub_10021AC0` 或 `sub_10020710`）和 `a3`（`v5`，来自 `sub_1000FF30`）都在 `sub_10013B40` 里被消费。
- 只要在 `sub_10013B40` 入口把 `Src` 改成"1 个全屏 RECT"，并且把 `a3` 的脏矩形依据屏蔽（或让 `left` 非空走另一分支？不行），就能覆盖。
- 但 `a3`（`v5`）的脏矩形段落是独立的，即使 `Src` 改了，`v5` 段还会加入自己的区域。不过 `IntersectRect(全屏, rcSrc2)` 仍是 `rcSrc2` 子集，最终并集仍是全屏（因为 `Src` 已经是全屏）。所以只改 `Src` 就够，不需要动 `a3`。
- 更简洁：hook `sub_10013B40` 入口，直接调用原函数，但在此之前把 `Src` 的 `*(DWORD*)Src` 改为 1，并把 `Src+4` 写成 `this+240` 的全屏（`this` 在 ecx）。但 `this+240` 是内部矩形，hook 里能拿到 `this`（ecx），可以直接读 `*(RECT*)(this+240)`。或者用 `GetSystemMetrics` 构造全屏。

**具体 hook 实现要点：**

- `sub_10013B40` 是 `__thiscall`，`this` 在 ecx，栈参数：`Src`（[esp+4]）、`a3`（[esp+8]）、`left`（[esp+0xC]）、`a5`（[esp+0x10]）。
- Hook 入口（5 字节 jmp），保存原前 5 字节，跳板执行。
- 在 hook 函数里：
  ```c
  int Hook_sub_10013B40(int this, char* Src, int a3, char* left, LONG* a5) {
      if (Src && *(DWORD*)Src) {
          *(DWORD*)Src = 1;
          RECT* r = (RECT*)(Src + 4);
          // 方案 A：用 this+240
          *r = *(RECT*)(this + 240);
          // 方案 B：用屏幕全屏
          // r->left = 0; r->top = 0;
          // r->right = GetSystemMetrics(SM_CXSCREEN);
          // r->bottom = GetSystemMetrics(SM_CYSCREEN);
      }
      return Original_sub_10013B40(this, Src, a3, left, a5);
  }
  ```
  注意 `__thiscall` 在 x86 上 ecx 传 this，hook 函数需要用 `__fastcall` 或 naked 汇编包装来保证 ecx 正确。Detours 库可以处理 `__thiscall`。

- 但 `Src` 的缓冲区大小：调用点 `OutBuffer[3204]` 和 `v39`（`tagRECT` 4 个 LONG = 16 字节）。如果 `Src` 指向 `v39`，`v39` 只有 16 字节，写 `Src+4` 的 RECT（16 字节）刚好占满 `v39`，不越界。`Src` 指向 `OutBuffer` 更安全。但 `sub_100144D0` 的 `Src` 参数来自 `OutBuffer` 或 `v39`？看 `sub_100157C0`：`sub_100144D0(OutBuffer, 0)` 和 `sub_100144D0(&Src, 0)`，`Src` 是 `int Src`，`&Src` 是 4 字节指针，后面 `v39` 是 RECT。所以 `&Src` 缓冲区实际是 `Src`(4) + `v39`(16) = 20 字节，写 `Src+4` 的 RECT 正好落在 `v39`，安全。
  - 但 `sub_100144D0` 里 `sub_10013B40(Src, a3, 0, &v36)` 的 `Src` 就是 `sub_100144D0` 的 `Src` 参数。所以 hook `sub_10013B40` 时写 `Src+4` 是安全的（缓冲区至少 20 字节，`Src+4` 的 16 字节 RECT 不越界）。

- 但 `*(DWORD*)Src` 原值可能是 1（`sub_10021AC0` 分支）或来自 `sub_10020710` 的数量。改成 1 后，`sub_10013B40` 的循环只处理 1 个 RECT，即我们写的全屏。

**另一个 hook 点：`sub_10021AC0`**

如果只想覆盖事件触发的刷新区域，hook `sub_10021AC0` 即可：
```c
BOOL Hook_sub_10021AC0(const RECT* this, LPRECT lprcDst) {
    BOOL ret = Original_sub_10021AC0(this, lprcDst);
    lprcDst->left = 0; lprcDst->top = 0;
    lprcDst->right = GetSystemMetrics(SM_CXSCREEN);
    lprcDst->bottom = GetSystemMetrics(SM_CYSCREEN);
    return ret;
}
```
但 `sub_10020710` 分支不经过 `sub_10021AC0`，所以不能全覆盖。

**Hook 组合建议：**

- 主 hook：`sub_10013B40`（覆盖所有脏矩形入口）
- 辅助 hook：`sub_10021AC0`（可选，若 `sub_10013B40` hook 不够早，或想从源头改）
- 不建议 hook `sub_100144D0`，因为它内部 `a3` 依据还在，且 `sub_100141B0` 分支未覆盖。

**风险与注意：**

1. `sub_10013B40` 可能被其他模块调用（不只 `sub_100144D0`），hook 后会影响所有调用者。需确认没有其他调用点依赖精确脏矩形。
2. `this+240` 是裁剪边界，可能不是屏幕全屏（可能是窗口客户区）。若要真正全屏，用 `GetSystemMetrics` 或 `GetSystemMetrics(SM_CXVIRTUALSCREEN/SM_CYVIRTUALSCREEN)` + `GetSystemMetrics(SM_XVIRTUALSCREEN/SM_YVIRTUALSCREEN)` 支持多显示器。
3. `Src` 缓冲区大小：确认所有调用点缓冲区 >= 20 字节。`sub_100144D0` 的调用点已确认；若 `sub_10013B40` 有其他调用者，需单独确认。
4. `sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37;`，若 `Src` 为空（数量 0），hook 里判断后改写为 1 会强制编码全屏，可能改变原有"无变化不编码"的行为，导致一直编码全屏（CPU 升高）。这是"替换为全屏"的预期副作用。
5. 编码尺寸变化：全屏编码数据量远大于脏矩形，`a5` 链表、缓冲区 `a1+216/220/224` 的大小是否足够需确认。`sub_100144D0` 里 `sub_100214C0` 按行取数据，`xLeft.bottom - xLeft.top` 是全屏高度，循环会跑更多行，缓冲区需能容纳。原代码里 `a1+484` 是图像缓冲区，全屏时可能不够，需检查分配逻辑（未给出）。
6. Hook `sub_10013B40` 的 `__thiscall` 调用约定：x86 下用 Detours 的 `DetourAttach` 可以正确处理；手写 inline hook 需用 `__fastcall` 包装（ecx=this, edx 空闲）或 naked 汇编。

**如果只 hook 一个函数，选 `sub_10013B40`。**

**如果必须从"获取刷新区域"语义上 hook，选 `sub_10021AC0` + `sub_10020710`（后者未知，风险大）。**

**补充：`sub_10013B40` 里 `LABEL_12` 之前的 `sub_1000FF30(&rc1, &a3)` 和 `EqualRect` 逻辑可能触发格式切换/重建，hook 入口改 `Src` 不影响这段，但若格式切换失败返回 0，全屏也不会编码。需确认 `sub_1000FF30` 不依赖 `Src` 内容。从代码看它只读 `Src` 首 DWORD 判空（在 `LABEL_37` 之前），`sub_1000FF30(&rc1, &a3)` 用的是 `a3`，与 `Src` 无关，安全。**

**给出 hook 代码框架（C++ / Detours 风格）：**

```cpp
typedef int (__thiscall *Fn_sub_10013B40)(void* thisPtr, char* Src, int a3, char* left, LONG* a5);
Fn_sub_10013B40 Original_sub_10013B40 = nullptr;

int __fastcall Hook_sub_10013B40(void* thisPtr, void* /*edx*/, char* Src, int a3, char* left, LONG* a5)
{
    if (Src && *reinterpret_cast<DWORD*>(Src)) {
        *reinterpret_cast<DWORD*>(Src) = 1;
        RECT* r = reinterpret_cast<RECT*>(Src + 4);
        // 用内部裁剪矩形（通常是显示区域）
        *r = *reinterpret_cast<RECT*>(reinterpret_cast<char*>(thisPtr) + 240);
        // 或真全屏：
        // r->left = 0; r->top = 0;
        // r->right = GetSystemMetrics(SM_CXSCREEN);
        // r->bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return Original_sub_10013B40(thisPtr, Src, a3, left, a5);
}
```

注意 `__fastcall` 在 MSVC x86 上 ecx=第一参、edx=第二参，这里把 `thisPtr` 放 ecx，`edx` 占位，后面栈参数与 `__thiscall` 一致，所以可以转调。

**结论汇总：**

- 推荐 hook：`sub_10013B40` 入口，改 `Src` 为 1 个全屏 RECT。
- 可选辅助：`sub_10021AC0`（事件刷新区域源头）。
- 不必 hook：`sub_100144D0`（内部 `a3` 依据仍会加脏矩形，但被全屏并集覆盖，效果一样；不过 hook `sub_10013B40` 更彻底）。
- 需确认：`this+240` 是否全屏、缓冲区大小、其他调用者、编码缓冲区容量。

</details>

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

<details><summary>思考</summary>

用户问：这个 hook 函数 `Hook_DispDXGIGetScreenUpdate` 能不能作为 hook 转发的目标。

需要分析：
1. 这是 hook 的是 `DispDXGIGetScreenUpdate` 函数，不是之前分析的 `sub_10013B40`。
2. 函数签名：`BOOL __cdecl Hook_DispDXGIGetScreenUpdate(UINT outputIndex, DispDXGIScreenUpdate* update)`
3. 结构体：`DispDXGIScreenUpdate { DWORD count; RECT rects[200]; }`
4. 逻辑：
   - 如果原始函数不存在返回 FALSE
   - 如果未加载返回原始函数
   - 如果 update 为空返回 FALSE
   - 如果 UpdateRect 为空或不是当前 update，则更新 UpdateRect
   - 调用 `SetUpdateRectToFull(outputIndex)` 把 update 设置为全屏
   - 返回 TRUE

这个函数是 hook 转发目标，需要判断：
1. 函数签名是否与原始函数匹配？`__cdecl` 是否正确？需要看原始 `DispDXGIGetScreenUpdate` 的调用约定。
2. 逻辑是否正确：直接调用 `SetUpdateRectToFull` 后返回 TRUE，**没有调用原始函数** `OriginalDispDXGIGetScreenUpdate`。这意味着它完全绕过了原函数。这是否合适？
3. `SetUpdateRectToFull` 需要把 `update->count = 1` 且 `update->rects[0]` 为全屏。但 update 由谁初始化？调用方可能传入了已分配的结构体。
4. 如果原函数有其他副作用（比如填充 count、rects 之外的字段，或者做初始化），绕过原函数可能导致后续处理出错。

需要对比之前分析的 `sub_10013B40`：
- `sub_10013B40` 的 Src 结构是 `*(DWORD*)Src` = count，`Src+4` 是 RECT 数组。这跟 `DispDXGIScreenUpdate` 结构非常相似！`count` + `RECT rects[]`。
- `DispDXGIScreenUpdate` 正好就是 `count; RECT rects[200]`，与 `sub_10013B40` 消费的 `Src` 格式一致。
- 所以 `DispDXGIGetScreenUpdate` 很可能就是产生 `Src` 的函数（脏矩形来源），即 `sub_10020710` 或类似函数，或者上游某个接口。

那么 hook `DispDXGIGetScreenUpdate` 作为转发目标：
- 它是脏矩形的**源头**之一，直接在这里改为全屏，比 hook `sub_10013B40` 更上游。
- 但需要确认：
  a) `DispDXGIGetScreenUpdate` 是否就是 `sub_10020710` 或 `sub_10021AC0` 的调用对象？从结构看，`sub_10020710(OutBuffer)` 填充的 `OutBuffer` 结构，首 DWORD 是 count，后面是 RECT，与 `DispDXGIScreenUpdate` 高度吻合。所以 `sub_10020710` 很可能内部调用 `DispDXGIGetScreenUpdate`。
  b) 如果只 hook 这一个函数，能否覆盖所有脏矩形路径？`sub_10021AC0` 分支（`this+3` 的 RECT）可能不经过 `DispDXGIGetScreenUpdate`。从 `sub_100157C0` 看，`sub_10020710(OutBuffer)` 分支走轮询，而 `sub_10021AC0` 走事件通知。如果两者是不同来源，hook 一个覆盖不全。
  c) 返回值 `TRUE` 但未调用原函数：如果原函数负责填充 `update` 的某些字段（如 count 之外的元数据）或做状态更新，绕过会出问题。但结构体只有 `count` 和 `rects`，`SetUpdateRectToFull` 若正确设置 count=1 和 rects[0]=全屏，则数据上完整。
  d) 如果原函数返回 FALSE 表示"无变化"（count=0），hook 直接返回 TRUE 并设置 count=1 全屏，这会把"无变化"变成"有变化"，导致每次轮询都编码全屏。这可能就是用户想要的"替换脏矩形至全屏"，但要注意 CPU 和带宽。
  e) `UpdateRect` 缓存：`if (!UpdateRect || UpdateRect != update) UpdateRect = update;` 这个逻辑有点怪。它缓存了第一次的 update 指针，之后如果指针变化就更新。但后面没有使用 `UpdateRect` 做任何事，只是 `SetUpdateRectToFull(outputIndex)`。这个缓存看起来是多余的或未完成的逻辑。`SetUpdateRectToFull` 不接受 `update` 参数，只接受 `outputIndex`，那它如何修改 `update`？可能 `SetUpdateRectToFull` 内部使用了全局的 `UpdateRect` 指针。如果是这样，缓存是必要的。
   f) `SetUpdateRectToFull(outputIndex)` 的参数 `outputIndex` 是 UINT，而 update 是传入的指针。`SetUpdateRectToFull` 可能需要 outputIndex 来定位对应的缓冲区，但它如何知道要改的是 `update` 这个指针指向的结构？如果它内部用全局 `UpdateRect`，那 `UpdateRect` 的赋值是必要的。但 `UpdateRect != update` 时更新，意味着同一 outputIndex 可能对应不同 update？不太合理。通常每个 outputIndex 有固定的 update 缓冲区。这个缓存逻辑需要审查。

5. 函数签名：原始 `DispDXGIGetScreenUpdate` 的签名未知。如果原始是 `__cdecl` 且参数是 `(UINT, DispDXGIScreenUpdate*)`，则匹配。如果是 `__thiscall` 或 `__stdcall`，则不匹配，hook 会破坏栈。这是关键缺失信息。

6. `EXTERN_GUARD`、`IS_LOADED`、`OriginalDispDXGIGetScreenUpdate`、`UpdateRect`、`SetUpdateRectToFull` 都是外部符号，未给出定义。

7. 返回值：如果原函数返回 BOOL 表示成功/有更新，hook 总是返回 TRUE（除了 update 为空或未加载）。这可能导致调用方认为每次都有更新，即使实际没有。对于"全屏"策略，这是预期的（每次轮询都全屏），但需要确认调用方是否依赖返回值区分"有/无更新"。如果调用方在返回 TRUE 后还会检查 `update->count`，那设置 count=1 就一致。如果调用方只看返回值，则每次都会编码全屏。

8. 线程安全：`UpdateRect` 全局指针的赋值没有同步，如果多线程调用可能竞态。`DispDXGIGetScreenUpdate` 可能被多线程调用。

总结回答：
- 从结构看，`DispDXGIScreenUpdate` 与 `sub_10013B40` 消费的 `Src` 格式一致（count + RECT 数组），`DispDXGIGetScreenUpdate` 很可能是脏矩形源头，作为 hook 目标比 `sub_10013B40` 更上游，覆盖该来源路径时可行。
- 但有几个问题：
  1. **签名匹配**：原始函数调用约定未知，`__cdecl` 是否正确需验证。如果原函数是 `__thiscall`/`__stdcall`，栈会崩。
  2. **未调用原函数**：完全绕过 `OriginalDispDXGIGetScreenUpdate`，如果原函数有初始化、状态更新、字段填充（比如 count 之外的东西、或者 rects 之外的元数据），会丢失。虽然结构体看起来只有 count+rects，但原函数可能还负责别的副作用（如释放资源、更新内部状态、处理 outputIndex 切换）。
  3. **覆盖范围不全**：`sub_100157C0` 中 `sub_10021AC0` 分支不走 `DispDXGIGetScreenUpdate`，所以如果只 hook 这个，事件通知路径的脏矩形仍是局部。需要确认 `DispDXGIGetScreenUpdate` 是否就是 `sub_10020710` 的底层实现，以及 `sub_10021AC0` 是否独立。
  4. **`SetUpdateRectToFull` 的正确性**：它只接受 `outputIndex`，不接收 `update`，如何修改 `update->count` 和 `update->rects[0]`？依赖全局 `UpdateRect`？这需要看 `SetUpdateRectToFull` 实现。如果它修改的是另一个全局结构而非传入的 `update`，则 hook 无效。
  5. **返回值语义**：总是返回 TRUE 会把"无更新"变成"有更新"，导致每次轮询全屏编码，CPU/带宽上升。这可能是预期的，但要确认调用方逻辑。
  6. **`UpdateRect` 缓存逻辑**：`if (!UpdateRect || UpdateRect != update) UpdateRect = update;` 看起来多余或未完成，且无同步。
  7. **缓冲区大小**：`rects[200]`，`SetUpdateRectToFull` 设置 count=1 安全；但如果原函数可能填满 200 个，hook 绕过它则不会溢出。不过如果 `SetUpdateRectToFull` 内部遍历 count 个 rect，需确保 count 被设为 1。

- 作为"hook 转发目标"（即 Detour 的目标函数），技术上可以，但需要满足：
  - 签名完全匹配（包括调用约定、参数类型）。
  - hook 函数应调用 `OriginalDispDXGIGetScreenUpdate` 或完全替代其语义；当前代码是"完全替代"，需确认原函数无必要副作用。
  - `SetUpdateRectToFull` 必须真正修改 `update` 指向的结构（通过 `UpdateRect` 全局或直接传参）。
  - 需要覆盖所有脏矩形路径（可能还需 hook `sub_10021AC0` 或 `sub_10013B40` 作为补充）。

- 与之前推荐的 `sub_10013B40` hook 对比：`DispDXGIGetScreenUpdate` 更上游、更符合业务语义（如果它确实是 DXGI 桌面复制的脏矩形获取），但覆盖范围取决于它是否是唯一来源。`sub_10013B40` 是最终汇聚点，覆盖所有来源，更保险。

建议：**可以，但需验证签名和 `SetUpdateRectToFull` 实现；建议同时 hook `sub_10013B40` 作为兜底，或改在 `sub_10013B40` 入口统一处理。**

还需要指出缺少的信息。

</details>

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

<details><summary>思考</summary>

我们需要回答用户：如果使用 hook 方式替换脏矩形至全屏或干掉脏矩形依据，需要 hook 什么函数。给了 struct UpdateRects { DWORD count; RECT rects[200]; }; 这意味着 Src 参数就是这种结构：第一个 DWORD count，后面 RECT 数组。

需要分析代码中哪些函数是获取/传递脏矩形的关键。目标：替换脏矩形为全屏幕，或者干掉得到脏矩形的依据。Hook 方案需要选择 hook 点。

我们已有：
- sub_100157C0 中构造 OutBuffer，`*(DWORD*)OutBuffer = 1; sub_10021AC0((LPRECT)&OutBuffer[4]); sub_100144D0(OutBuffer,0);` 这里 OutBuffer 前 4 字节是 count=1，后面是 RECT（由 sub_10021AC0 填充）。这符合 UpdateRects 结构。另一个分支 `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);` 同样。
- 超时分支 `memset(OutBuffer,0,...); if (sub_10020710(OutBuffer)) { ... sub_100144D0(OutBuffer,v16); }` 这里 OutBuffer 应该是 UpdateRects 结构，由 sub_10020710 填充。
- sub_100144D0 参数 Src 就是 UpdateRects*，调用 sub_10013B40(Src, a3, 0, &v36)。
- sub_10013B40 中：`if (!*(DWORD*)Src) goto LABEL_37;`，然后 `v12 = (const RECT*)(Src+4); do { IntersectRect(&rcDst, (const RECT*)(this+240), v12); sub_10024010(&rcDst); ++v11; ++v12; } while (v11 < *(DWORD*)Src);` 这明确 Src 是 UpdateRects*，count 在偏移0，rects 从偏移4开始。

所以 hook 方案可以：

1. Hook `sub_100144D0` 入口，在它接收 Src 后，修改 Src 指向的 UpdateRects：将 count 设为 1，rects[0] 设为全屏（或 this+240 对应矩形？）。但 sub_100144D0 是 __userpurge，第一个参数 a1@ecx 是 this，Src 是栈参数？原型 `int __userpurge sub_100144D0@<eax>(int a1@<ecx>, void *Src, int a3, char a4)`。Src 是第二个参数（栈）。Hook 这个函数需要知道调用约定和参数位置。可以 hook 函数入口，替换实现或 inline hook，修改 Src 内容。但需要知道全屏矩形。全屏矩形可以从 `this+240` 获取？在 sub_100144D0 中 a1 是 this，偏移 +240 是用于 CopyRect 的矩形（之前 sub_10013B40 中 `CopyRect((LPRECT)(v7 + 240), &rc1)`，v7 是 this，所以 a1+240 是显示区域矩形）。所以 hook sub_100144D0 时可以用 `*(RECT*)(a1+240)` 作为全屏。但用户可能想要真正的全屏，可以用 GetSystemMetrics。不过 a1+240 可能是窗口客户区或屏幕矩形，需确认。

2. Hook `sub_10013B40` 入口或内部：这是最终处理脏矩形的函数。Hook 它，修改 Src 参数（UpdateRects*）或直接让函数忽略 Src 内容。但 sub_10013B40 是 __thiscall，this 在 ecx，参数在栈。Src 是第二个参数。可以 hook 入口，在跳转原函数前修改 Src 的 count 和 rects。但 Src 可能是只读或调用者栈上的缓冲区，修改它会影响调用者，但调用者一般之后不再使用（OutBuffer 是局部，sub_100144D0 返回后不再用？在 sub_100157C0 中 OutBuffer 循环复用，每次 memset 或重新填充，所以修改没问题）。注意 sub_10013B40 内还会使用 v5（a3）的脏矩形依据，如果只改 Src，还要处理 v5 分支。但 v5 分支加入的区域是 `IntersectRect(全屏, rcSrc2)`，如果 Src 已经全屏，并集还是全屏，所以不改 v5 也无害。若想彻底干掉依据，可以 hook sub_10013B40 后让 v5 条件不成立或直接跳过。

3. Hook `sub_10021AC0`：它填充一个 RECT（this+3 即偏移0x30）。调用点只填了一个 RECT，count 已经设为1。如果 hook sub_10021AC0 让它写入全屏矩形，就能让事件分支的 UpdateRects 变成全屏。但超时分支 `sub_10020710` 不经过它。所以只 hook 它不完整。

4. Hook `sub_10020710`：它填充 OutBuffer（UpdateRects），用于超时分支。Hook 它，在返回 true 后修改 OutBuffer 为全屏。但需要知道 OutBuffer 指针参数。原型未知（从调用 `sub_10020710(OutBuffer)` 看只有一个参数）。可以 hook 它，调用原函数后如果返回 true，把 OutBuffer->count 设为 1，rects[0] 设为全屏。但需要全屏矩形，可能从 this 获取，但 sub_10020710 没有 this 参数？调用时在 sub_100157C0 中，a1 是 this，但 sub_10020710 只接收 OutBuffer。可以在 hook 中通过全局或从调用者获取 a1 不方便。

5. 更集中的 hook 点：`sub_10024010` 是“把 RECT 加入区域集合”的函数（被 sub_10013B40 调用多次）。Hook 它，忽略传入的 rcDst，改为加入全屏矩形。但全屏矩形在 sub_10013B40 内是 `this+240`，sub_10024010 的调用者没有把 this 传给它（参数是 &rcDst），所以 hook 它无法知道全屏矩形。可以硬编码全屏（GetSystemMetrics），或者 hook 后调用原函数前把 *rcDst 改成全屏。这样所有加入的区域都会变成全屏，包括 Src 循环和 v5 分支。但 `sub_10024010` 也可能被其他路径调用，影响范围大。需要确认它是否只用于这里。从代码看，sub_10013B40 中两处调用 `sub_10024010(&rcDst)`，其他地方未给出。如果只用于脏矩形合并，hook 它是最简单的：每次调用前把 rcDst 改成全屏矩形。但这样会多次加入全屏，区域集合去重后还是全屏。缺点是如果 sub_10024010 还用于其他逻辑（比如其他过滤），会误伤。

6. Hook `sub_10023F70(&rc)` 或 `sub_10024170(a5)`：这些是获取最终区域集合边界的函数。如果 hook `sub_10023F70` 让它返回全屏 RECT，那么最终 `rc` 就是全屏。但 `sub_10024170(a5)` 是把区域集合转成链表，如果集合里还是脏矩形，最终链表还是脏矩形，`sub_100144D0` 编码时遍历的是 a5 链表。所以只改 rc 不够。除非 hook `sub_10024170` 让它往 a5 里只放全屏。但 sub_10024170 参数是 a5，没有 this，全屏需硬编码或从全局取。

7. Hook `sub_10022D20(v7+440, &rcSrc)`：在 sub_10013B40 中遍历 a5 链表时，对每个 rcSrc 调用 `sub_10022D20(v7+440, &rcSrc)`，这是把矩形设置到渲染/编码对象。Hook 它，把 rcSrc 改成全屏。这样不管 a5 链表里是什么，最终送给编码的都是全屏。但 a5 链表可能包含多个脏矩形，会多次调用 sub_10022D20；如果每次都改成全屏，会多次设置全屏，可能重复编码或产生多帧。需要看 sub_10022D20 的语义。从 `sub_10022D20(v7+440, &rcSrc)` 和之前 `sub_10022D20(v7+440, (RECT*)(v7+240))` 看，它是把矩形传给 H264/显示过滤器。若多个脏矩形，会多次调用。如果改成全屏，每个脏矩形都变全屏，可能导致重复。可以进一步 hook `sub_10024170` 或 `a5` 链表生成，让链表只有一个全屏矩形。

8. 最干净的是 hook `sub_10013B40` 入口，修改 `Src` 的 UpdateRects 为 `{count=1, rects[0]=全屏}`，并让 `v5` 分支不加入额外区域（或保留也无害）。这样后续 `sub_10023E70` 清空区域集合，循环只加入全屏，`v5` 分支如果条件成立加入的是全屏与 rcSrc2 的交集（全屏子集），并集还是全屏；`sub_10023F70` 取边界得到全屏；`sub_10024170` 生成链表只含全屏（如果区域集合只有全屏，链表就一个全屏）。这是最符合“替换脏矩形至全屏幕”的 hook 点。

但 hook `sub_10013B40` 需要修改栈上的 Src 指向的内容。Src 是参数，指向调用者的缓冲区（OutBuffer 或 &v39/Src）。我们可以在 hook 的 trampoline 中，先修改 `Src->count=1; Src->rects[0]=全屏;` 再调用原函数。全屏矩形如何获取？在 sub_10013B40 内部有 `this+240`，但 hook 入口时 ecx 是 this（__thiscall），可以读 `[ecx+240]` 得到 RECT。这是最准确的“显示区域”。如果要求物理全屏，可以用 GetSystemMetrics。

注意 sub_10013B40 签名：`int __thiscall sub_10013B40(int this, char *Src, int a3, char *left, LONG *a5)`。参数在栈上：this 在 ecx，Src 是第一个栈参数（[esp+4] 在进入时），a3 是 [esp+8]，left 是 [esp+0xC]，a5 是 [esp+0x10]（考虑返回地址）。Hook 入口时需正确取 Src。可以用 detour 库。修改 Src 内容前要确保可写；它是调用者栈/堆缓冲区，通常可写。

另外，如果不想修改 Src 内容（可能担心调用者后续使用），可以 hook 后复制一份 UpdateRects 到本地，把 Src 指向本地副本再调用原函数。但原函数可能不会保留 Src 指针，调用期间有效即可。简单起见直接改原缓冲区，因为调用者之后会重新填充（OutBuffer 每次 memset 或重新赋值）。

还需要处理 `sub_10013B40` 中 `if (!*(DWORD*)Src) goto LABEL_37;` 如果 Src->count 原为 0，我们改成 1 后不会跳转，会走完整流程。这正是我们想要的：即使没有脏矩形，也强制全屏。但注意如果 Src->count 原为 0，调用者可能认为“无变化”而不调用 sub_100144D0？实际上 sub_100144D0 被调用时 Src 指向的 count 可能为 0（超时分支 `memset(OutBuffer,0,...); if (sub_10020710(OutBuffer)) { ... }`，只有返回 true 才调用，可能 count>0）。但 `sub_10013B40` 开头 `if (!*(DWORD*)Src) goto LABEL_37;` 表示 count=0 时跳过脏矩形处理，直接处理 v5 或返回。如果我们在 hook 中把 count 改成 1，就会强制走脏矩形处理，加入全屏。这符合“强制全屏”。但要注意如果原 count=0 且 v5 也无效，原函数可能返回 0 或 v6=0；改成 1 后返回 1，可能影响调用者逻辑（sub_100144D0 最后返回 sub_10012F10(v28)，v6 影响返回值？sub_100144D0 调用 sub_10013B40 后如果成功会继续编码）。需要谨慎：如果原本没有变化，强制全屏会一直编码全屏，帧率可能升高。这正是用户想要的？他们想替换脏矩形至全屏，可能希望每次有事件就全屏。如果 count=0 时也强制全屏，可能过多。可以根据需求选择：只在 count>0 时替换，或始终强制。

用户说“替换脏矩形至全屏幕，或（并）干掉得出脏矩形的‘依据’”。Hook 方案应说明两个层面：
- Hook 数据入口：sub_100144D0 / sub_10013B40，修改 UpdateRects。
- Hook 脏矩形生成函数：sub_10021AC0、sub_10020710、sub_1000FF30/区域计算等。

我们需要回答“需要 hook 什么函数”。应该列出优先级和理由，并给出具体 hook 实现思路（伪代码）。还提到 struct UpdateRects 验证了 Src 布局。

还要注意 sub_100144D0 本身也直接调用 sub_100141B0 当 `*(a1+264)>=100`，可能绕过 sub_10013B40？看 sub_100144D0：`if (*(int*)(a1+264) >= 100) return sub_100141B0(Src, (void*)a3);` 所以如果这个条件成立，脏矩形处理走 sub_100141B0，不经过 sub_10013B40。因此只 hook sub_10013B40 可能漏掉这条路径。需要检查 sub_100141B0 是否也处理 Src。未给出实现。所以最上游的 hook 点是 `sub_100144D0` 入口，在它分派到 sub_100141B0 或 sub_10013B40 之前修改 Src。这样覆盖两条路径。Hook sub_100144D0 后，修改 `Src->count=1; Src->rects[0]=全屏`。全屏从 `a1+240` 取（a1 是 this，在 ecx）。但 sub_100144D0 的 a1 在 ecx，是 __userpurge（类似 thiscall），Src 是栈第一个参数。Hook 入口时 ecx 是 a1，栈 [esp+4] 是 Src（假设没有其他隐藏参数）。需要确认 `__userpurge` 参数：`int __userpurge sub_100144D0@<eax>(int a1@<ecx>, void *Src, int a3, char a4)`。a1 在 ecx，Src 在栈，a3 在栈，a4 在栈。返回地址在栈顶。所以 Src = [esp+4]（进入 hook 时，如果 hook 是 jmp 到 trampoline，esp 指向返回地址）。a1 = ecx。

修改 Src 内容后，调用原 sub_100144D0。这样 sub_100141B0 和 sub_10013B40 都收到全屏 UpdateRects。这是最集中的 hook 点，且覆盖所有路径。但注意 `sub_100144D0` 可能被其他不相关的地方调用（从代码看只在 sub_100157C0 中调用），影响可控。

然而，`sub_100144D0` 内部还有 `sub_10013B40(Src, a3, 0, &v36)`，其中 a3 是 v5（格式/帧信息），如果 Src 被改成全屏，sub_10013B40 中 v5 分支仍可能加入额外区域（全屏子集），无害。所以 hook sub_100144D0 足够。

另外，`sub_100144D0` 开头 `if (*(int*)(a1+264) >= 100) return sub_100141B0(Src, (void*)a3);` 如果 hook 在入口修改 Src，sub_100141B0 也会收到全屏。好。

如果用户想“干掉得出脏矩形的依据”，可以 hook 那些生成脏矩形的函数，让它们不产生脏矩形，或者让 Src->count=0？但我们要全屏，所以不是干掉，而是覆盖。真正“依据”包括：
- `sub_10021AC0`（从对象取刷新 RECT）
- `sub_10020710`（获取数据/脏矩形）
- `sub_10013B40` 中的 `sub_1000FF30(&rc1,&a3)` 和 `v5` 区域计算
- `sub_10024010`（区域合并）
- `sub_10023F70`/`sub_10024170`（区域集合转链表）

Hook 优先级建议：
1. **首选：Hook `sub_100144D0` 入口**（覆盖所有 UpdateRects 入口，直接改 Src 为全屏）。需要全屏矩形时读 `[ecx+240]`，或硬编码 `GetSystemMetrics`。
2. **次选：Hook `sub_10013B40` 入口**（如果确认 `a1+264 < 100`，即不进入 sub_100141B0）。同样改 Src。
3. **如果只针对事件分支：Hook `sub_10021AC0`**，让它把 `lprcDst` 写成全屏。但超时分支 `sub_10020710` 仍需 hook。
4. **如果想在区域合并层统一：Hook `sub_10024010`**，调用前把 `*rcDst` 改成全屏。这样所有加入区域集合的矩形都变全屏。但影响所有调用点，且全屏需硬编码或从全局获取（此函数没有 this）。
5. **如果想让编码器只收全屏：Hook `sub_10022D20`**，在设置矩形前改成全屏。但 a5 链表可能有多个矩形，需配合让链表只有一个；可以 hook `sub_10024170` 或直接改 a5 链表。

还要注意 `sub_100144D0` 中 `Src` 是 `void*`，结构是 UpdateRects。修改时：
```c
struct UpdateRects { DWORD count; RECT rects[200]; };
```
确保 count 不超过 200。设为 1。

全屏矩形来源：`a1+240` 是 `this` 的显示区域。在 sub_100144D0 中，`CopyRect(v8+12, (const RECT*)(a1+240))` 表明 a1+240 是源矩形。在 sub_10013B40 中，`CopyRect((LPRECT)(v7+240), &rc1)` 且 `IntersectRect(..., (const RECT*)(this+240), ...)`，所以 a1+240 是裁剪/显示区域。用它作为全屏比较合理。若需要物理屏幕，可用 `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)` 构造 `{0,0,cx,cy}`。

需要提醒：hook 修改 Src 后，调用者可能后续还会使用 Src 的内容？在 `sub_100157C0` 中：
- 事件分支 `OutBuffer` 是局部，调用 `sub_100144D0(OutBuffer,0)` 后循环继续，下次会重新 `*(DWORD*)OutBuffer=1; sub_10021AC0(...)`，所以修改不影响。
- `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0);` 中 `Src` 是局部 int，`v39` 是局部 RECT，`&Src` 作为 UpdateRects*，count 在 Src，rect 在 v39（紧随其后）。修改 Src->count 和 rects[0] 会改 `Src` 和 `v39`，之后不再使用。
- 超时分支 `OutBuffer` 是局部，`memset` 后 `sub_10020710` 填充，调用 `sub_100144D0(OutBuffer,v16)` 后循环继续，下次 `memset` 重新清空。修改安全。
所以直接改 Src 内容安全。

但注意 `&Src` 结构：`int Src; struct tagRECT v39;` 在栈上，`Src` 后紧接 `v39`，所以 `(UpdateRects*)&Src` 的 `rects[0]` 正好是 `v39`。修改 `count=1` 和 `rects[0]` 是合法的。但 `v39` 大小 16 字节，后面还有 `OutputString` 等，`UpdateRects` 声明 rects[200] 只是逻辑上允许，实际只写 1 个 RECT 没问题。

Hook 实现伪代码（以 sub_100144D0 为例，使用 MinHook/Detours 思路）：

```c
typedef int (__fastcall *sub_100144D0_t)(int a1, void* Src, int a3, char a4); // 注意实际调用约定
// 实际 __userpurge 类似 __thiscall：a1 in ecx，其余在栈。Hook 时可用 naked 或 detour 处理 ecx。
// 为简化，可用 inline hook 在入口处修改 [esp+4] 指向的 UpdateRects，然后跳回原函数。

// 假设我们有一个 hook 函数：
void Hook_sub_100144D0() {
    // 在入口处，ecx = a1, [esp] = 返回地址, [esp+4] = Src, [esp+8]=a3, [esp+0xC]=a4
    // 读取 a1 的显示矩形
    int a1;
    __asm mov a1, ecx;
    UpdateRects* ur = *(UpdateRects**)((char*)&Src + ...); // 从栈取
    if (ur) {
        RECT full = *(RECT*)(a1 + 240); // 或 GetSystemMetrics
        ur->count = 1;
        ur->rects[0] = full;
    }
    // 跳回原函数
}
```

但更推荐使用 detour 库，写一个替换函数，先修改参数再调用原始函数。由于 __userpurge 的 ecx 参数，替换函数需要匹配。可以用汇编包装。

如果不想处理调用约定，**更简单的 hook 点是 `sub_10024010`**，因为它是标准 `__cdecl` 或 `__stdcall`（从调用 `sub_10024010(&rcDst)` 看，参数一个指针，可能是 `__cdecl`）。Hook 它，在调用原函数前把 `*rcDst` 改成全屏。全屏可以硬编码为屏幕矩形。但这样会忽略所有传入的脏矩形，包括 v5 分支和 Src 循环，最终区域集合只含全屏（多次加入）。这是最简单的“干掉依据”方式，且不需要知道 this。缺点是如果 sub_10024010 还被其他地方用于非脏矩形区域，会全局影响。从现有代码看，它只在 sub_10013B40 中出现两次，很可能就是脏矩形合并专用。可以查交叉引用确认。如果只有这两个调用点，hook 它非常合适。

另一个简单 hook 点：`sub_10024170(a5)`，它是把区域集合转成 a5 链表。Hook 它，在调用原函数前清空区域集合？不行，它参数是 a5，不知道区域集合地址（v7+620）。可以 hook 后直接往 a5 里插入一个全屏矩形，并跳过原函数。但需要知道链表操作函数 sub_10012FB0 等。较复杂。

`sub_10023F70(&rc)` 是取区域集合边界，hook 它让它返回全屏，但 a5 链表仍由 `sub_10024170(a5)` 从区域集合生成，区域集合还是脏矩形，所以 a5 链表还是脏矩形。除非同时 hook `sub_10024170`。所以不如 hook `sub_10024010`。

`sub_10022D20(v7+440, &rcSrc)` 是最终把矩形送给编码器。Hook 它，修改 `rcSrc` 为全屏。但 a5 链表有几个脏矩形就调用几次，每次全屏，可能重复。可以额外 hook `sub_10024170` 让 a5 只有一个全屏，或者 hook `sub_10013B40` 让 a5 只有一个全屏。所以还是 hook 上游更好。

总结回答结构：
- 先确认 `struct UpdateRects` 与代码对应：`Src` 即 `UpdateRects*`，`Src->count` 在偏移0，`Src->rects` 在偏移4。
- 推荐 hook 点：
  1. **首选：`sub_100144D0`**（入口修改 Src 的 count/rects）。覆盖所有 UpdateRects 进入路径，包括 `sub_100141B0` 和 `sub_10013B40`。需要处理 `__userpurge` 调用约定（ecx=this，栈参数 Src）。全屏可从 `[ecx+240]` 取，或 `GetSystemMetrics`。
  2. **备选：`sub_10013B40`**（入口修改 Src）。如果确认不走 `sub_100141B0`。同样需要 `this` 取 `+240`。
  3. **最简：`sub_10024010`**（区域合并函数）。Hook 后把传入的 RECT 改为全屏。所有脏矩形依据（Src 循环、v5 分支）都被覆盖。需要硬编码全屏或全局获取。适合“干掉依据”。
  4. **分支专用**：`sub_10021AC0`（事件分支的 RECT 来源）和 `sub_10020710`（超时分支的 UpdateRects 来源）。分别 hook 可精准控制，但覆盖不全。
  5. **最终输出**：`sub_10022D20` 可强制编码全屏，但可能重复，需配合链表只含一个矩形。
- 给伪代码示例（以 hook sub_100144D0 和 sub_10024010 为例）。
- 提醒：hook 修改 Src 内容时确保缓冲区可写、count 不越界；若 count 原为0，是否强制全屏取决于需求；全屏矩形用 `a1+240` 还是物理屏幕需确认 `a1+240` 语义。
- 需要确认 `sub_100144D0` 是否还有别的调用者、`sub_10024010` 是否只用于脏矩形、`a1+240` 是否等于全屏。缺少 `sub_100141B0`、`sub_10024010` 实现，但 hook 不需要实现，只需替换。

还要注意 hook `sub_100144D0` 时，`sub_100144D0` 返回 `int`，替换函数需要返回相同值。可以写：
```c
int __fastcall Hook_sub_100144D0(int a1, void* Src, int a3, char a4) {
    if (Src) {
        UpdateRects* ur = (UpdateRects*)Src;
        RECT full = *(RECT*)(a1 + 240); // 或 GetSystemMetrics
        ur->count = 1;
        ur->rects[0] = full;
    }
    return original_sub_100144D0(a1, Src, a3, a4);
}
```
但 `__fastcall` 会把前两个参数放 ecx/edx，而原函数 a1 在 ecx，Src 在栈。所以直接 `__fastcall` 不匹配。需要用 `__thiscall` 或 naked。可以写：
```c
int __thiscall Hook_sub_100144D0(int a1, void* Src, int a3, char a4) // 但 __thiscall 只有 this 在 ecx，其余栈，正好匹配 __userpurge 的 a1@ecx + 栈参数
```
MSVC 的 `__thiscall`：this 在 ecx，其余参数从右到左压栈。原 `__userpurge` 的 `a1@<ecx>` 且 Src,a3,a4 在栈，调用约定类似 `__thiscall`。所以可以用 `__thiscall` 定义替换函数：
```c
int __thiscall Hook_sub_100144D0(int a1, void* Src, int a3, char a4) {
    ...
    return original_sub_100144D0(a1, Src, a3, a4);
}
```
但 `original_sub_100144D0` 也需要相同约定。可以用函数指针 `typedef int (__thiscall *fn_t)(int, void*, int, char);`。这可行。

对于 `sub_10024010`，原型可能是 `void __cdecl sub_10024010(RECT* rc)`，替换：
```c
void Hook_sub_10024010(RECT* rc) {
    RECT full = {0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    *rc = full;
    original_sub_10024010(rc);
}
```
但若 `sub_10024010` 不是 `__cdecl`，需确认。

回答中不要过度细节，但给出足够指导。

还要注意：用户说“或（并）干掉得出脏矩形的‘依据’”。可以解释：如果 hook `sub_10024010` 把每个传入矩形改成全屏，就等价于干掉所有依据，因为无论依据算出什么，最终加入区域集合的都是全屏。如果 hook `sub_100144D0` 修改 Src，则只是替换 UpdateRects 数据，但 `sub_10013B40` 内 `v5` 分支仍会基于 `a3` 加入区域（虽然并集后还是全屏，但依据仍在运行）。要彻底干掉依据，可以同时让 `v5` 条件不成立，例如 hook `sub_10013B40` 后修改 `a3` 为 0 或让 `left` 非空？但 `a3` 还用于格式判断，不能随便改。更安全的是 hook `sub_10024010` 覆盖。

我们还可以建议 hook `sub_1000FF30`？它是从 Src 和 a3 计算 rc1 的函数，`sub_10013B40` 开头调用 `sub_1000FF30(&rc1, &a3)`，如果失败返回 0。Hook 它让它总是成功并返回全屏？但 rc1 用于比较 `EqualRect(&rc1, this+240)` 和 `a3 != this+256`，如果返回全屏且等于 this+240，可能跳过初始化。不一定好。

最终回答应简洁清晰，列出 hook 目标、原因、伪代码、注意事项。

现在组织答案。

</details>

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

<details><summary>思考</summary>

用户问：这些函数里哪些是上游的，哪些是下游/汇聚的？sub_100144D0 做了什么？其它函数做了什么？

需要基于已给的三段代码（sub_100157C0、sub_100144D0、sub_10013870、sub_10021AC0、sub_10013B40）以及之前提到的函数，梳理数据流层次、上下游关系，并解释各函数职责。

要明确：
- 上游：产生脏矩形/刷新区域的
- 汇聚/下游：消费脏矩形、编码、发送

数据流：
sub_100157C0（主循环/线程）
  ├─ 事件 hHandle：Src=1; sub_10021AC0(&v39) → 得到1个RECT（来自对象+0x30），组成 UpdateRects → sub_100144D0
  ├─ 事件 hEvent：临界区 → sub_10012480 + sub_10011F80（H264初始化）
  ├─ 超时：sub_1000FE30 取数据；sub_10020710(OutBuffer) 填 UpdateRects → sub_10014DB0 或 sub_100144D0
  ├─ *(a1+656)==0 分支：*(DWORD*)OutBuffer=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0
  └─ *(a1+656)!=0：sub_10013870

sub_100144D0（汇聚/分派入口）
  - 若 a1+264 >= 100：转 sub_100141B0（另一条路径）
  - sub_10012EF0(&v36) 取容器
  - sub_10013B40(Src, a3, 0, &v36) 把 UpdateRects 转成区域/矩形链表
  - memcpy 原始帧数据 a1+484 → a1+216
  - 根据 sub_1000ECA0(a1+440)-4 <= 3 设置 JPEG/H264 头
  - 遍历链表节点，取矩形 xLeft
  - sub_10021990(&xLeft, &xLeft) 坐标/边界调整？
  - sub_10010670, sub_100107E0 对矩形进一步处理（可能是对齐、扩展、裁剪）
  - 按行 v13 循环：sub_100214C0 取行；EncodeToJPEGBuffer 编码；虚函数 +52 发送；SetRect(v8+32,...)；sub_1000FF90 发送
  - 累计统计 a1+268/272/276/280
  - sub_10012F10(v28) 释放

sub_10013B40（脏矩形汇聚/区域集合构建）
  - 判断 *(DWORD*)Src（count）为0则跳过
  - sub_1000FF30(&rc1, &a3) 取源尺寸/格式
  - 比较 rc1 与 this+240，以及 a3 与 this+256（分辨率/格式变化检测）
    - 变化：sub_100210B0/sub_100229A0 重置；CopyRect 更新 this+240；更新 this+256；a3<=8 则返回0；left 分支初始化 H264 或 memcpy；否则 sub_10022D20 更新显示过滤器
  - LABEL_12: sub_10023E70(v7+620) 清空区域集合
  - 遍历 Src->rects：IntersectRect(rcDst, this+240, v12); sub_10024010(&rcDst) 加入区域集合
  - v5 分支：若满足条件，算 rcSrc2，IntersectRect，sub_10024010 加入
  - sub_10023F70(&rc) 取区域集合边界
  - 若 sub_100219E0(&rc) >= 0x2000：sub_10024170(a5) 区域→a5链表
    否则：sub_10012FB0 插入新节点到 a5
  - sub_10022260/sub_10021A40(v7+440) 显示过滤器相关
  - GdiFlush
  - 遍历 a5 链表：对每个矩形 sub_10022D20(v7+440, &rcSrc) 更新显示过滤器
  - GdiFlush
  - v6=1
  - LABEL_37: 若 v5 且 v5 有帧数据：根据格式复制/转换数据，调用 sub_10023A60(v34)，sub_10023C60(...)，然后临界区 sub_1000FF90 发送
  - 若 v6 且 v5：sub_10023C60 清理

sub_10013870（通知/提交）
  - 若 this+660：临界区 this+140；sub_10013290(0x10) 分配节点；初始化；sub_100133F0；SetEvent(this+168)
  - 否则：sub_1000FF90(this+672, this+676, 1)；调用 this+664 虚函数+16

需要明确回答：
1. 上下游分层
2. sub_100144D0 具体做了什么
3. 其它函数职责

要组织清晰。可能用表格或分层图。

注意要指出缺少实现无法确定的部分。

用户说“哪些是上游的，哪些是下游/汇聚的”——这里“上游”指产生 UpdateRects/脏矩形的源，“下游/汇聚”指消费、编码、发送。也可以从数据流角度：源→汇聚→消费。

sub_100144D0 是汇聚点（统一入口），sub_10013B40 是脏矩形→区域集合的转换/汇聚，sub_10024010 是区域合并汇聚点，sub_10023F70 是区域集合边界聚合，sub_10024170 是区域集合→链表，sub_10022D20 是显示过滤器更新（消费区域），sub_1000FF90 是发送（最终下游）。

上游：
- sub_10021AC0：从对象+0x30 读 1 个 RECT（事件分支）
- sub_10020710：填充 UpdateRects（超时分支）
- sub_1000FE30：取待编码数据（超时分支）
- sub_1000FF30：取源尺寸/格式（sub_10013B40 内）
- v5 字段本身：来自 a3，携带帧格式信息

中游/汇聚：
- sub_100144D0：统一分派入口
- sub_10013B40：UpdateRects → 区域集合 → a5 链表，并处理分辨率变化/数据格式转换
- sub_10023E70：清空区域集合
- sub_10024010：矩形并入区域集合（汇聚点）
- sub_10023F70：取区域集合边界
- sub_100219E0：面积
- sub_10024170：区域集合→a5 链表
- sub_10012EF0/sub_10012FB0/sub_10012D20/sub_10012F10：容器/链表操作
- sub_10021990/sub_10010670/sub_100107E0：矩形调整（在 sub_100144D0 中）
- sub_100214C0：取行数据

下游：
- EncodeToJPEGBuffer：JPEG 编码
- 虚函数 +52：编码/发送
- sub_1000FF90：发送（网络/管道）
- sub_10022D20：显示过滤器更新（消费区域）
- sub_10023A60/sub_10023C60：数据/清理
- sub_1000FF30：格式检测

sub_10013870 是另一条路径（非 656==0），属于通知/提交，不是脏矩形汇聚。

要写得清楚。注意 sub_100144D0 在 a1+264>=100 时转 sub_100141B0，这也是下游分派。

还要说明 sub_100144D0 的“做了什么”要逐步：
1. 阈值分派
2. 取容器
3. 调 sub_10013B40 把 UpdateRects 转成 a5 矩形链表
4. 拷贝原始帧
5. 设置图像头（分辨率、格式）
6. 遍历 a5 矩形，对每个矩形做坐标调整、按行取数据、JPEG 编码或原始发送、SetRect、sub_1000FF90
7. 统计耗时
8. 释放容器

要提到 sub_100144D0 里 `sub_1000ECA0(a1+440)-4 <= 3` 判断格式（4..7），设置 `*(WORD*)(v7+14)=24`、`*(DWORD*)(v7+16)=0`、`*(DWORD*)(v8+28)=24`、`CopyRect(v8+12, a1+240)`。

还要指出 sub_100144D0 里 `v8 = *(_DWORD *)(a1 + 220)` 是输出缓冲区，`a1+216` 是输入/编码缓冲，`a1+220` 是输出包缓冲。

结构：
- 一、数据流分层图
- 二、上游（产生脏矩形/数据）
- 三、汇聚层（sub_100144D0 / sub_10013B40 及内部汇聚函数）
- 四、下游（编码/发送/显示过滤器）
- 五、sub_100144D0 逐步说明
- 六、其它函数职责表
- 七、hook 选点与上下游关系
- 八、缺少信息

尽量简洁但完整。中文回答。

</details>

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

<details><summary>思考</summary>

用户想知道如何通过Hook来更改脏矩形的来源，而不是直接修改矩形内容。用户给出了一个`UpdateRects`结构体，包含`count`和`rects`数组。用户想知道需要Hook哪些函数。我需要分析`sub_10013B40`中脏矩形的来源，并确定可以通过Hook哪些函数来干预。为了全面覆盖可能的Hook点，我将同时进行多项搜索，以覆盖从底层脏矩形捕获到最终`UpdateRects`传递的整个链路。

</details>

> 🔍 搜索：Windows 脏矩形 捕获 Hook 函数 BitBlt GetUpdateRect | GetUpdateRect hook 脏矩形 全屏 修改 | DwmGetWindowAttribute hook 脏矩形 来源 | 桌面复制 API 脏矩形 回调 hook

<details><summary>思考</summary>

搜索结果显示了一些相关条目。结果0是`GetUpdateRect_I`，结果1提到了`GetUpdateRect`和脏矩形，结果2提到了`GetUpdateRgn`。结果3提到了“Manipulate system/visible clipping region”，可能涉及`BitBlt`。结果4提到了WPF/Direct3D表面的脏矩形检测。结果0（桌面复制API）显示了`GetFrameDirtyRects`。用户可能在使用桌面复制API。另外，之前分析过的`sub_10020710`可能是一个自定义函数，用于获取脏矩形。用户想知道要Hook哪些函数。我需要根据`sub_10013B40`的逻辑来推断。`sub_10013B40`接收一个`Src`参数，其中包含矩形数量和一个矩形数组。这个`Src`可能来自`sub_10021AC0`或`sub_10020710`。`sub_10021AC0`只是复制一个RECT。而`sub_10020710`可能是一个自定义函数，用于填充脏矩形列表。用户提供的`UpdateRects`结构体看起来像是自定义的，包含`count`和`rects`数组。这可能就是`sub_10020710`或类似函数所填充的结构。因此，Hook点可能包括`sub_10020710`、`GetUpdateRect`、`GetUpdateRgn`、`BitBlt`，或者桌面复制API中的`GetFrameDirtyRects`。我需要提供一份全面的Hook策略。为了全面了解相关Hook技术，我需要同时搜索这些潜在的Hook点。

</details>

> 🔍 搜索：Hook GetUpdateRect 全屏 脏矩形 | Hook GetUpdateRgn 脏矩形 | Hook BitBlt 脏矩形 捕获 | IDXGIOutputDuplication GetFrameDirtyRects hook | Hook sub_10020710 脏矩形

<details><summary>思考</summary>

搜索结果中，关于Hook GetUpdateRect的全屏修改、Hook GetUpdateRgn、Hook BitBlt、以及IDXGIOutputDuplication::GetFrameDirtyRects的Hook都找到了相关页面。其中GetUpdateRect的搜索结果提到“取两个矩形的最大化区域(也就是全屏幕)”，这提供了一种通过修改InvalidateRect来间接影响GetUpdateRect结果的方法。BitBlt的Hook结果提到了用MinHook过滤BitBlt。Desktop Duplication API的结果确认了GetFrameDirtyRects是获取脏矩形的地方。用户提供的UpdateRects结构体可能来自自定义函数sub_10020710，但搜索结果中关于Hook sub_10020710的直接信息很少。我的回答将围绕Hook策略展开，首先分析脏矩形的可能来源，然后按优先级介绍可Hook的函数，最后讨论Hook时机、工具选择以及如何用UpdateRects结构体替换数据。

</details>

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

<details><summary>思考</summary>

用户想了解如何通过Hook技术获取绑定CreateDIBSection的内存DC的脏矩形，并给出了UpdateRects结构体。我需要搜索相关API和Hook点。搜索计划中已经列出了几个查询，我会同时搜索这些内容。

</details>

> 🔍 搜索：GDI脏矩形 获取 GetUpdateRect GetClipBox 内存DC | CreateDIBSection dirty rect tracking hook BitBlt StretchBlt | GDI hook 脏矩形 InvalidateRect UpdateWindow BeginPaint | GetClipBox 内存DC 返回 无效 矩形

<details><summary>思考</summary>

搜索结果出来了。关于“GDI脏矩形 获取 GetUpdateRect GetClipBox 内存DC”的搜索，结果1（cnblogs）和结果3（aliyun）讨论了GetUpdateRect和GetClipBox的区别，可能有用。关于“CreateDIBSection dirty rect tracking hook BitBlt StretchBlt”的搜索，结果2（stackoverflow）提到了CreateDIBSection对象以及BitBlt、StretchBlt的用法，但可能没有直接涉及脏矩形跟踪。关于“GDI hook 脏矩形 InvalidateRect UpdateWindow BeginPaint”的搜索，结果4（cloud.tencent）提到了GetUpdateRgn，可能有用。关于“GetClipBox 内存DC 返回 无效 矩形”的搜索，结果6（stackoverflow）提到GetClipBox可以用于窗口DC，但内存DC可能不适用。为了获取更详细的信息，我需要同时打开几个相关的页面。

</details>

> 🌐 打开：https://www.cnblogs.com/bandaoyu/p/16752971.html

> 🌐 打开：https://topic.alibabacloud.com/tc/a/using-getupdaterect-and-getclipbox_8_8_32042248.html

> 🌐 打开：https://cloud.tencent.cn/developer/ask/sof/102016169?from=16139#1

> 🔍 搜索：GDI 脏矩形 跟踪 hook BitBlt 内存DC CreateDIBSection | GetUpdateRect 内存DC 脏矩形 | CreateDIBSection 脏矩形 跟踪 hook | GetClipBox 脏矩形 内存DC | UpdateRects 结构体 脏矩形 GDI hook

<details><summary>思考</summary>

搜索结果显示了一些相关资源。结果8中的“nvda/nvdaHelper/remote/gdiHooks.cpp”看起来很有用，它提到了Hook内存DC的创建以及BitBlt。结果12中的“基于MirrorDriver驱动的GDI消息拦截与桌面UI变化区域检测技术”可能涉及GDI消息拦截。另外，关于GetClipBox对内存DC可能不适用的问题，结果11显示Wine的提交“Fix GetClipBox return value for non-memory DCs”暗示内存DC的GetClipBox行为可能不同。用户的问题要求计算事先准备好的内存DC的脏矩形，并询问如果使用Hook，需要Hook什么函数。我的回答将涵盖几个方面：首先解释内存DC脏矩形跟踪的挑战，然后讨论可能的Hook点，包括BitBlt/StretchBlt、GDI绘制函数（如TextOut、FillRect等），以及CreateDIBSection和SelectObject来跟踪DC和位图。接着会给出一个使用UpdateRects结构体进行脏矩形累积的伪代码示例。最后会说明缺少哪些信息。

</details>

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

<details><summary>思考</summary>

用户的需求现在明确了：目标 DC 是一个动态视频帧（由 CreateDIBSection 创建的图像，每帧更新），需要计算的是**两帧之间**的脏矩形（帧间差分），而不是 hook 绘制 API 来累积脏矩形。

这是一个完全不同的方向：不是 hook GDI 绘制函数，而是对两块帧缓冲区做像素级差分，得到变化区域。

需要回答：
1. 帧间差分计算脏矩形的算法（按行/块扫描，生成 UpdateRects）
2. 具体实现（如何用 SSE2/memcmp 加速，如何分块，如何合并矩形）
3. 如果坚持用 hook 路线，hook 什么？——但帧间差分本质上不需要 hook GDI，只需要知道帧缓冲区地址和何时新帧就绪。Hook 的点变成：知道"新帧写入完成"的时机（比如 BitBlt 到该 DC、GdiFlush、或者编码线程的 WaitForSingleObject 事件）。
4. 结合前面的代码，指出在哪里接入。

让我组织回答：

**方案 A：帧间差分（推荐，不依赖 hook 绘制 API）**

- 维护两块缓冲区：prev 和 cur（或者直接双缓冲/三缓冲）
- 每帧拿到 DIB Section 的 ppvBits，与上一帧做差分
- 差分算法：
  - 逐行 memcmp，快速跳过相同行
  - 相同行跳过；不同行再逐像素/逐块比较
  - 生成脏矩形：按行段生成，然后合并相邻行段为矩形
  - 输出到 UpdateRects { count, rects[200] }
- 性能优化：SSE2/AVX2 比较，块级（如 16x16 或 32x8）哈希/比较
- 坐标系：DIB 是 bottom-up 还是 top-down 需要注意

**方案 B：Hook 路线**

如果坚持 hook，帧间差分本身不需要 hook 绘制；但需要 hook 来知道：
- 何时新帧就绪（事件/信号）
- DIB Section 的创建（CreateDIBSection）以拿到 ppvBits
- 或者 hook BitBlt / StretchDIBits，在源是视频解码输出、目标是该 DC 时，直接记录目标矩形（这就是"绘制依据"路线，不是帧间差分）

用户明确说"改成计算2帧之间脏矩形"，所以重点是方案 A。但要回答"如果使用 hook，又是怎么样，需要 hook 什么函数"。

对于帧间差分 + hook：
- Hook `CreateDIBSection`：捕获 ppvBits 和位图尺寸
- Hook `SelectObject`：关联 HDC
- Hook `BitBlt`/`StretchDIBits`/`GdiFlush`：作为"帧完成"的信号点，在该点触发差分（或设置标志让编码线程做差分）
- 或者 hook 解码器输出帧的 API（如 FFmpeg 的 av_frame / DirectShow 的 Receive）

实际上，如果视频帧是通过 BitBlt 从解码器画到内存 DC 的，那么 hook BitBlt 既能拿到目标矩形（绘制依据），也能触发帧间差分。但帧间差分更精确，因为解码器可能画整帧但只有部分变化。

结合前面的代码：
- `sub_100157C0` 主循环里 `sub_10020710(OutBuffer)` 获取数据，`OutBuffer` 里是 `count + RECT 数组`（这正是 UpdateRects 结构！`OutBuffer[0]=count`，后面是 RECT）
- 实际上前面代码里 `OutBuffer` 布局：`*(DWORD*)OutBuffer = 1; sub_10021AC0(&OutBuffer[4])`，即 count=1，rect 在 +4。这与 UpdateRects { DWORD count; RECT rects[...]; } 完全一致！
- 所以 `sub_10020710(OutBuffer)` 就是在填充这个结构，返回值表示是否有脏区
- `sub_10013B40(Src, ...)` 里 `*(DWORD*)Src` 是 count，`Src+4` 是 RECT 数组——一致

所以替换点：把 `sub_10020710` 的实现（或调用它的地方）改为帧间差分结果。但 `sub_10020710` 实现未给出。

更实际的接入点：在主循环里，当新帧就绪（事件触发/超时）时，调用自己的差分函数，填充 `OutBuffer`（UpdateRects），然后继续走 `sub_100144D0`。

或者：Hook 路线下，在 BitBlt 到目标 DC 后，标记"帧更新"，让差分逻辑在编码线程里跑。

**差分算法细节**

DIB Section 可能是 32bpp BGRA、24bpp BGR 等。假设 32bpp，stride = width*4（可能有对齐）。

算法 1：行级快速筛选
```c
for (y = 0; y < height; y++) {
    if (memcmp(prev + y*stride, cur + y*stride, stride) != 0) {
        // 该行有变化，找出左右边界
        // 逐像素或逐 16 字节块比较
    }
}
```
但 memcmp 只告诉"有没有变"，不告诉左右边界。可以：
- 先用 memcmp 判断整行是否相同，相同则跳过
- 不同则在该行内用 SIMD 找第一个和最后一个不同的像素/块

算法 2：块级比较（tile-based）
- 把图像分成 16x16 块，每块用 memcmp 或 SIMD 比较
- 不同的块标记为脏块
- 把相邻脏块合并成矩形
- 输出 UpdateRects

算法 3：行段生成 + 矩形合并
- 对每个不同行，找 [x0, x1) 变化段
- 连续多行的相似段合并为矩形
- 用贪心或区间合并

合并策略：UpdateRects 只有 200 个，所以需要合并阈值。常见做法：
- 如果脏矩形总面积 > 某比例，直接返回全屏 1 个矩形
- 相邻行段垂直合并，水平合并
- 用扫描线/区间树

**性能**
- 1080p 32bpp = 8MB 每帧。memcmp 整帧约 1-2ms（内存带宽 ~10GB/s，8MB 读两遍 16MB，~1.6ms）。可接受。
- 用 SSE2/AVX2 的 `_mm_cmpeq_epi32` + `_mm_movemask_epi8` 可以加速并找到具体位置。
- 或者用 `movdqu` 16 字节比较，`pmovmskb` 得到 16 位掩码，非零即变化。

**与 hook 的关系**

帧间差分不需要 hook 绘制 API。但需要：
1. 知道 DIB Section 的 ppvBits 和尺寸 → Hook `CreateDIBSection`
2. 知道何时新帧完成 → 
   - 方案 i：Hook `BitBlt`/`StretchDIBits`（目标为视频帧 DC），在调用后设标志/触发差分
   - 方案 ii：Hook `GdiFlush`
   - 方案 iii：不用 hook，直接用主循环里的事件（`WaitForMultipleObjects` 返回，说明有新帧信号）来触发差分
3. 如果帧是通过其他方式（如解码器直接写 ppvBits），则需要 hook 解码输出或帧拷贝函数

结合前文代码：主循环 `sub_100157C0` 中，`hHandle` 事件触发时走 `sub_10021AC0` + `sub_100144D0`；超时分支走 `sub_10020710`。所以可以在这些点前后插入差分。

**关键：双缓冲**
帧间差分需要保留上一帧。如果 DIB Section 是单缓冲（解码器直接覆盖），需要自己 memcpy 一份 prev，或者在解码器写入前先保存。这会增加开销（8MB memcpy ~1ms）。如果解码器用双/三缓冲，可以拿到两个缓冲区指针。

**回答结构**
1. 澄清：帧间差分不需要 hook 绘制 API，只需知道缓冲区和帧就绪时机
2. 差分算法（分块/行段 + 合并成 UpdateRects）
3. 代码示例
4. 如果需要 hook：hook 什么（CreateDIBSection 拿 ppvBits，BitBlt/StretchDIBits/GdiFlush 作为帧完成信号；或者 hook 解码输出）
5. 接入到前文代码的位置
6. 缺少信息

注意用户说"如果使用的是hook，又是怎么样的，需要hook什么函数"——所以两条路都要讲：纯差分（不需要 hook）和 hook 辅助（用于定位缓冲区和时机）。

还要注意 `UpdateRects` 结构：`{ DWORD count; RECT rects[200]; }`，正好对应 `OutBuffer[0] = count`，`OutBuffer+4` 开始 RECT 数组。这个结构就是 `sub_10020710` 输出、`sub_10013B40` 输入的格式。

坐标系：DIB 可能是 top-down（biHeight 负）或 bottom-up（biHeight 正）。RECT 的 top/bottom 语义需要与 `this+240` 等保持一致。从 `sub_10013B40` 看，RECT 使用 left/top/right/bottom，应与 DC 坐标一致。

最后给出差分伪代码 + 合并算法 + hook 清单。

关于合并到 200 个矩形：可以简单策略——如果脏区总面积 > 阈值（比如 50%），直接返回全屏；否则按行段合并，垂直方向合并相似 x 范围的行。或者分块后 BFS 合并连通块。

性能考虑：可以直接采样/降采样比较（每 2 像素比较一次）来加速，但会漏细节。

写代码时注意 DIB 的 stride 对齐：`stride = ((width * bpp + 31) / 32) * 4`。

还要注意：如果 DIB 是 32bpp 且 alpha 通道变化但 RGB 不变，是否算脏？通常视频帧 alpha 无关，可以只比较 RGB。可以用掩码比较。

我给出一个完整但简洁的实现框架。

关于"干掉得出脏矩形的依据"——上一轮用户说这次不直接搞依据、不改全屏，而是帧间差分。所以结论是：把脏矩形来源替换为帧间差分结果，填入 UpdateRects，然后走原有 `sub_10013B40` 路径。原有依据（`Src` 参数的脏矩形、`v5` 的脏矩形）可以保留但会被差分结果覆盖/替代，或者直接传自己构造的 UpdateRects。

实际上更简单：调用 `sub_100144D0` 时，`Src` 参数就是 UpdateRects 指针。原来 `Src` 来自 `sub_10020710(OutBuffer)` 或 `sub_10021AC0`。现在改为：差分填充 `OutBuffer`，然后 `sub_100144D0(OutBuffer, ...)`。`sub_10013B40` 内部的 Src 循环会读到我们的差分矩形。至于 v5 的脏矩形依据，那是另一条（格式/桌面更新），可以保留。

好，组织答案。

</details>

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

<details><summary>思考</summary>

用户说：目标 DC 是一个动态视频帧，需要改成计算“两帧之间的脏矩形”。除了 hook，还可以调用函数、修改代码。

这意味着：DC 内容是视频帧（比如每帧由解码器 Blit 到 DIB Section，或者由 GDI 绘制视频帧）。现在要计算第 N 帧与第 N-1 帧之间的脏矩形（像素差异区域）。这实际上是帧差法/变化检测。

思路：
1. 保留上一帧的副本（back buffer），每帧完成后，将当前帧与上一帧逐像素比较（或按块/行比较），得出差异矩形，合并成 UpdateRects。
2. 由于目标是 DIB Section，内存可以直接访问（ppvBits），所以不需要 Hook，直接在代码中调用像素比较函数即可。
3. 需要一个“帧边界”的判定：即何时算一帧完成（在 sub_100157C0 中，每次 sub_10020710 / sub_1000FF90 之后，或 hHandle 事件后）。实际上在原有代码中，sub_10013B40 就是获取脏矩形的入口，我们可以修改它：把“从 Src 和 v5 取脏矩形”改为“与上一帧比较得出脏矩形”。

具体方案：
- 分配一块与 DIB Section 同尺寸的缓冲区作为 prev frame。
- 在每一帧被处理时（sub_10013B40 的入口，或 sub_100157C0 的循环中），执行帧差比较：
  - 比较当前 DIB 像素与 prev 缓冲区，找出有差异的行区间和列区间，或按块扫描。
  - 对差异区域做合并/聚类，生成最多 200 个 RECT，填入 UpdateRects。
  - 拷贝当前帧到 prev 缓冲区。
- 然后在 sub_10013B40 中使用这个 UpdateRects 替代原来的 Src/v5 脏矩形。

也可以是“调用函数”：写一个 ComputeFrameDiffRects(curBits, prevBits, width, height, stride, format, UpdateRects*) 函数，从外部调用或在代码中插入。

还可以利用 GDI 的现成 API：
- 用 BitBlt 把两帧做 XOR（SRCINVERT），然后检查结果是否全黑来快速判定有变化；或者用 GetDIBits 读回比较。但本质还是内存比较。
- 更高效的：逐行 memcmp，找到不同行，然后在该行内找到不同的起始/结束像素，合并成 RECT。
- 也可以分块（例如 16x16 或 32x32 块）比较，得到块级脏矩形，再合并成大矩形，减少矩形数量。
- 使用 SIMD 加速比较。

Hook 方案（用户也问了 hook 怎么做）：
- Hook 帧提交点：比如 hook BitBlt / StretchDIBits / 解码后 Blit 的函数，在每次帧绘制完成后比较。
- 但既然能改代码，直接改更简单。在 sub_100157C0 或 sub_10013B40 中插入比较逻辑。
- 如果帧是通过某个函数写入 DIB 的，可以 hook 那个函数（如 sub_1000FF90 或 EncodeToJPEGBuffer 之前），在写完帧后比较。

关键问题：DIB Section 的像素布局（RGB/BGR、stride、bit depth）。需要知道 a1+216 指向的是什么（可能是 DIB bits）。从代码看 a1+216 是拷贝了 a1+484 的数据，a1+484 可能是 DIB Section 的 bits 指针或 BMP 头+像素。memcpy size 是 sub_10021A10(*(a1+484))——这可能是位图总大小（含头）。所以 a1+216 是格式化的 DIB 数据（含 BITMAPINFOHEADER + 像素）。DIB Section 的 bits 可以直接从 CreateDIBSection 的 ppvBits 获得，但代码里用了 memcpy 从 484 到 216，可能 484 是原始 DIB 缓冲。

因此方案要在现有 DIB 数据上做帧差。

给出具体实现：

1. 定义 UpdateRects 及全局 prev buffer。
2. 写 CompareFrames 函数：
   - 参数：当前帧 bits、上一帧 bits、宽、高、stride、bpp、UpdateRects* out。
   - 算法：按行扫描，逐行 memcmp，若不同则找该行内差异的列范围；把连续的不同行合并成矩形；或者更简单用分块。
   - 用分块 16x16 比较更易合并且数量可控。块级别差异后，把相邻的块合并成矩形。
   - 限制 out->count <= 200，超出则合并或返回全屏。
3. 修改 sub_10013B40：
   - 在 LABEL_12 之前插入：if (计算帧差) 用 UpdateRects 填充 a5 或替换 Src 的矩形循环。
   - 或者更直接：改写 Src/v5 的读取为从 UpdateRects 读取。
4. 修改 sub_100157C0：在每次 hHandle 事件 / sub_10020710 之后，调用 CompareFrames 更新 prev，并生成 UpdateRects，传给 sub_100144D0。但 sub_100144D0 内部会调用 sub_10013B40，所以也可以让 sub_10013B40 自己去比较。
   - 注意 sub_10013B40 被调用时，当前帧数据在哪里？在 this+216（经过 memcpy 的）或 this+484？比较应该在当前帧被完整写入之后、编码之前进行。sub_10013B40 入口处 Src 是脏矩形信息，v5 是某些参数。当前帧像素应该在 this+484 或某个 DIB bits。需要进一步确认，但可以指出。

关于 Hook 的做法：
- 如果不想改 sub_10013B40，可以 hook 帧写入完成点（例如 hook sub_1000FF90 或解码后 blit 函数），在写入完成后比较帧差，把结果写到一个共享 UpdateRects，然后让原代码读取（需要 hook sub_10013B40 的入口或 sub_10021AC0 来喂入）。
- 或者 hook sub_10013B40 的入口，替换其脏矩形输入。

但用户说“除了 hook，还可以调用函数，修改代码”，所以主推代码内嵌调用。

还需要考虑性能：1080p RGB 逐像素比较 ~2M 像素，memcmp 逐行很快；分块比较更快。可以用 memcmp 整行，不同则细化。SIMD 可选。

另外可以提到：如果两帧差异小于阈值，可以跳过编码（合帧），这是帧差法的附加好处。

给出伪代码和修改点。

注意用户的结构体 UpdateRects 有 count 和 rects[200]，需要确保不溢出。

还要注意 DIB 可能是自上而下还是自下而上（biHeight 正负）。stride 需要 4 字节对齐。

另外，比较时应该用“DIB bits”还是“含头的 DIB”？如果 a1+216 是完整 DIB（含 40 字节头 + 调色板 + 像素），需要定位像素偏移。从 sub_100144D0 看，*(v7+14)=24, *(v7+16)=0 等操作像是在写 BITMAPINFOHEADER 的字段（biBitCount 在 +14？实际上 BITMAPINFOHEADER: biSize 0, biWidth 4, biHeight 8, biPlanes 12, biBitCount 14, biCompression 16）。所以 *(v7+14)=24 是 biBitCount=24，*(v7+16)=0 是 biCompression=BI_RGB。这说明 a1+216 指向的是一个 BITMAPINFOHEADER（40 字节）+ 像素数据。像素从 +40 开始。sub_100214C0 用 (this+216)+40 作为像素指针。所以帧数据像素起始 = this+216+40。

那么比较时：curPixels = *(a1+216) + 40（或者 + 头大小 + 调色板）。宽高 stride 从头部或 this 结构取。从 sub_100144D0 看，宽高来自 xLeft 链表和 *(a1+204)（v27 是 a1+204，作为 sub_100214C0 的参数之一）。不过我们可以从 BITMAPINFOHEADER 读宽高。

stride = ((width * 24 + 31) / 32) * 4。

给出具体函数原型：

```c
BOOL ComputeFrameDiffRects(
    const BYTE* curBits,   // 当前帧像素起始
    BYTE* prevBits,        // 上一帧副本
    int width, int height, int stride,
    int bytesPerPixel,     // 3 或 4
    UpdateRects* out);
```

算法：
- 分块 B=16 或 32。对每个块，比较块内所有像素；不同则标记。
- 将标记的块合并成矩形：可以用简单的贪心合并（水平相邻合并成行段，垂直相邻段合并成矩形），或限制为若干大矩形。
- 如果差异块数量超过阈值或总面积超过阈值，直接输出全屏一个矩形。
- 否则输出合并后的矩形，最多 200 个。
- 比较可以用 memcmp 对每行块比较，或对 4 字节/8 字节 chunk 比较。

然后拷贝 curBits 到 prevBits。

修改代码位置：
方案 A（推荐）：在 sub_10013B40 开头，替换 Src 脏矩形循环为调用 ComputeFrameDiffRects，把结果写入 a5 或直接构造 Src 缓冲区。但 sub_10013B40 的参数 Src 是输入，我们要覆盖它——可以改函数体，忽略 Src+4 的矩形，改用我们自己的 UpdateRects 里的矩形。
方案 B：在 sub_100157C0 中，在每次调用 sub_100144D0 之前，先调用 ComputeFrameDiffRects，把得到的 UpdateRects 序列化成 Src 缓冲区（count + rects），然后传给 sub_100144D0。这样不改 sub_10013B40。但 sub_100144D0 的 Src 期望格式正是 count + RECT 数组，正好匹配！而 v5（a3）参数是某个格式描述，可以保持原样或传 0。

实际上 sub_100144D0 的 Src 就是脏矩形列表，所以方案 B 很自然：
```c
UpdateRects ur;
ComputeFrameDiffRects(curBits, prevBits, ..., &ur);
// 构造 Src 缓冲区：DWORD count + RECT[]
sub_100144D0((int)&ur, 0); // 但 sub_100144D0 期望 Src 是 int，且 *(int*)Src 是 count
```
UpdateRects 布局 count + rects[] 正好是 count + RECT 数组，与 sub_10013B40 读取 `*(DWORD*)Src` 和 `(RECT*)(Src+4)` 完全一致。所以可以直接把 &ur 作为 Src 传给 sub_100144D0！但注意 sub_100144D0 的第二个参数 Src 是 void*，而这里 a1 是 ecx（this），函数原型有点混乱。实际上 sub_100144D0 在 sub_100157C0 中调用为 sub_100144D0(OutBuffer, 0)，OutBuffer 是局部数组，第一 DWORD 是 count，后面是 RECT。所以直接传 &ur 即可，只要 ur 是 UpdateRects。

但 sub_100144D0 内部还会用 a3/v5 做格式判断（编码 JPEG 还是 H264 的头部？），所以 v5 参数需要提供。从 sub_100157C0 看，调用 sub_100144D0 时第二参数是 0 或 v16。v16 来自 sub_1000FE30。所以如果保持原有 v5 逻辑，应该在 sub_100157C0 中把脏矩形列表换成 UpdateRects，而 v5 仍传原来的 v16。

那么修改 sub_100157C0：
- 原来 `*(DWORD*)OutBuffer=1; sub_10021AC0(...); sub_100144D0(OutBuffer, 0);` 改为 `ComputeFrameDiffRects(...); sub_100144D0(&ur, 0);`
- 原来 memset(OutBuffer) + sub_10020710(OutBuffer) 那条路径，sub_10020710 负责填充脏矩形到 OutBuffer，改为调用 ComputeFrameDiffRects 填充 ur，然后 sub_100144D0(&ur, v16)。
- 但 sub_10020710 可能还填充了别的信息（比如 a1+484 的数据？），需要确认。从代码看 sub_10020710(OutBuffer) 返回非 0 表示有变化，OutBuffer 内容是 count+RECTs。而 sub_1000FE30 返回 v16（可能是一个格式描述指针）。所以可以替换。

但注意：当前帧像素数据在什么时候就绪？在 sub_100144D0 内部，它会 memcpy(a1+484 → a1+216) 然后编码。所以比较应该在 sub_100144D0 之前，用 a1+484（源 DIB）做比较。或者 a1+216 拷贝之后。由于 sub_100144D0 会改写 a1+216，我们在外部比较时用 a1+484 比较安全。

所以方案：
1. 在 a1 结构中额外分配 prev 缓冲（或全局）。
2. 在 sub_100157C0 每次准备脏矩形时，调用 ComputeFrameDiffRects(a1+484 的像素, prev, ...)。
3. 把结果作为 Src 传给 sub_100144D0。
4. 在比较后更新 prev。

但需要知道 a1+484 的像素布局。从 sub_100144D0 可见，memcpy 的大小是 sub_10021A10(*(a1+484))，即整个 DIB 大小，a1+484 可能是指向一个 DIB 结构（含头）。像素偏移需从头部解析。宽高可读 BITMAPINFOHEADER。

如果不想解析头，也可以从 a1+240（当前显示 RECT）得到宽高（right-left, bottom-top），从 a1+256 得到位深（a3 != *(v7+256) 的 a3 可能是位深 8/16/24/32？）。a3 <= 8 时返回 0，说明 a3 是位深，且必须 > 8。所以位深 = a3 或 *(a1+256)。

stride = ((width * bpp + 31) & ~31) / 8。像素起始 = a1+484 + 头大小。头大小：如果 a3 是 24，头 40 字节；如果带调色板（8bpp），还要加调色板大小。但代码 a3 <= 8 返回 0，说明不用调色板。所以像素 = *(a1+484) + 40（BITMAPINFOHEADER 40 字节）。

从 sub_100144D0：*(WORD*)(v7+14)=24 写 biBitCount，*(DWORD*)(v7+16)=0 写 biCompression，v7 = *(a1+216)。v8 = *(a1+220)，*(DWORD*)(v8+28)=24。v8 可能是输出 DIB 头。而像素在 v7+40（sub_100214C0 用 *(a1+216)+40）。所以 a1+484 作为输入也应该 +40 取像素。

不过 sub_10021A10(*(a1+484)) 可能是根据 BITMAPINFOHEADER 计算总大小（含头+像素）。所以 a1+484 指向完整 DIB。

因此比较函数输入像素 = *(BYTE**)(a1+484) + sizeof(BITMAPINFOHEADER)（假设 40 字节且无调色板）。

好，给出完整方案。

Hook 方案：如果不想改 sub_100157C0 的脏矩形来源，可以 hook sub_10020710 或 sub_10021AC0，让它们返回帧差结果。但更干净的是 hook sub_10013B40 入口，替换其 Src 和 v5。或者 hook BitBlt 等绘制函数，在绘制时累积——但视频帧是整帧刷新，用帧差更合理。

用户说“如果使用的是 hook，又是怎么样的，需要 hook 什么函数”。所以回答要包括：
- Hook 方案：hook 帧提交/绘制完成函数（如 sub_1000FF90、BitBlt、StretchDIBits），在 hook 中执行帧差比较，生成 UpdateRects，然后让原逻辑读取。或者 hook sub_10021AC0/sub_10020710 替换返回值。
- 需要的函数列表和原因。
- 与代码内嵌调用的对比。

还要提到分块比较的性能和精度权衡，以及 UpdateRects 200 上限的处理。

注意用户要求“计算事先准备好的内存dc的脏矩形”，所以计算的是内存 DC 的帧间差异，而不是系统窗口更新区域。这正符合帧差法。

整理回答结构：
1. 总体思路：帧差法，保留上一帧副本，逐帧比较，生成 UpdateRects。
2. 数据来源：DIB Section 的 ppvBits（或 a1+484 的 DIB），确认像素偏移、stride、bpp。
3. 帧差算法：分块比较（16x16 或 32x32），块级差异合并成 RECT，限制 200 个，超限降级全屏。
4. 代码修改点（推荐）：
   - 在 sub_100157C0 中，把 sub_10021AC0 / sub_10020710 得到的脏矩形替换为 ComputeFrameDiffRects 的结果，直接以 UpdateRects 作为 Src 传给 sub_100144D0。
   - 注意 prev 缓冲的分配、每帧后更新、线程安全（编码线程与绘制线程可能不同，sub_100157C0 是采集线程，比较在此线程做即可）。
   - 给出伪代码。
5. Hook 方案：
   - 如果不想改 sub_100157C0，可 hook 帧完成点：sub_1000FF90、BitBlt、StretchDIBits、sub_10020710、sub_10021AC0 等。
   - 在 hook 中比较并写入共享 UpdateRects，再让原函数读取。
   - 列出需要的 hook 点及原因。
6. 缺少的信息：
   - a1+484 的 DIB 像素偏移/头大小/调色板。
   - bpp 和 stride 的确切来源（a1+256、a1+204、宽高）。
   - 帧完成的确切时机（是否 sub_1000FF90 是最后一笔）。
   - prev 缓冲的生命周期和尺寸变化处理（分辨率变化时重建）。
   - 是否允许丢帧/合帧（帧差太小时跳过编码）。
   - 多线程访问 DIB 的同步。

还要注意：计算帧差时，当前帧可能正在被绘制（撕裂），需要 GdiFlush 或双缓冲同步。sub_10013B40 中有 GdiFlush 调用，说明绘制是异步的。帧差比较前应 GdiFlush。

给出 UpdateRects 合并策略的简单实现。

另外可以提到：如果两帧差异为 0，可以设置 count=0，这样 sub_100144D0 不会编码（sub_10013B40 开头 if (!*(DWORD*)Src) goto LABEL_37 返回 v6=0），从而跳过整帧，节省带宽。这正是帧差法的优势。

还要注意 sub_10013B40 中 v5 分支（a3 非空）仍会处理某种格式数据（可能是视频帧的压缩数据？），如果保留 v5 逻辑，它可能绕过 Src 脏矩形直接编码。看代码：如果 v5 且格式匹配，会走另一条编码路径（sub_10023A60 等），并 return 1，不经过 Src 的矩形循环？实际上 Src 循环在 LABEL_12 之后先执行了（如果 *(DWORD*)Src 非 0），然后才到 v5 分支。所以 Src 的矩形会先加入区域集合，v5 分支再补充。如果我们用帧差结果替换 Src，v5 分支仍会加入它自己的矩形，导致区域可能包含 v5 的脏矩形。要“干掉依据”，可以同时让 v5 传 0 或修改条件。但在 sub_100157C0 中调用 sub_100144D0 时第二参数就是 v16，v16 来自 sub_1000FE30，可能非空。所以如果只想用帧差，需要把 v16 置 0 或修改 sub_10013B40 忽略 v5。这点要提醒。

但用户这次说“不直接搞矩形的依据，不改成全屏，而是计算内存 dc 的脏矩形”——意味着他们想用帧差结果作为脏矩形，替代原有依据。所以需要把 Src 换成帧差结果，并考虑 v5 是否还要参与。可以建议：帧差结果作为 Src，v5 保持原样（它可能携带编码格式信息，不一定产生额外矩形？实际上 v5 分支确实会 IntersectRect 加入 rcDst，所以会额外加矩形，但如果在全帧差基础上，额外矩形是子集，不会扩大区域，只是多一次合并，无害。但如果 v5 矩形与帧差矩形不同，会扩大脏区，降低效率。所以如果要纯净帧差，应让 v5 的脏矩形分支失效，比如传 0 或改条件）。

好，组织答案。

</details>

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

<details><summary>思考</summary>

用户有一个像素数据指针 `bits`（动态更新的视频帧），需要修改 `sub_100157C0`，通过该像素数据计算脏矩形。

问题：
1) 需要更改函数的哪个部分？
2) 能否复用部分/全部原先脏矩形相关的函数？

让我仔细分析 `sub_100157C0` 中所有涉及脏矩形的地方：

### 脏矩形来源分析

`sub_100157C0` 中有 **4 处** 与脏矩形/刷新区域相关：

**位置 A（初始化，a1+656 == 0）**：
```c
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);
sub_100144D0(OutBuffer, 0);
```
- `OutBuffer[0] = 1` = count = 1
- `OutBuffer[4..]` = RECT（由 `sub_10021AC0` 从 `this+0x30` 复制）
- 调用 `sub_100144D0(OutBuffer, 0)` → `sub_10013B40(Src=OutBuffer, v5=0, ...)`

**位置 B（hHandle 事件，a1+656 == 0）**：
```c
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
```
- `Src = 1` = count = 1
- `v39` = RECT（`Src+4` 位置）
- 调用 `sub_100144D0(&Src, 0)` → `v5=0`

**位置 C（超时分支，第一次尝试）**：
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
- `sub_10020710(OutBuffer)` 填充 OutBuffer（可能是 count+rects 格式）
- `sub_100144D0(OutBuffer, v16)` → `v5 = v16 = sub_1000FE30(a1)`，非 0

**位置 D（超时分支，第二次尝试 v27==0 时）**：
```c
v18 = (void *)sub_1000FE30(a1);
if ( sub_10020710(OutBuffer) )
{
    if ( *(_DWORD *)(a1 + 656) )
        sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v18);
    else
        sub_100144D0(OutBuffer, v18);
}
sub_1000FFE0(a1);
```

关键问题：`sub_10020710(OutBuffer)` 是干什么的？从之前的分析看：
- `OutBuffer` 大小 3204 字节
- `OutBuffer[0]` 是 count
- `OutBuffer[4..]` 是 RECT 数组
- 3204 = 4 + 200 * 16 = 4 + 3200，正好是 `UpdateRects { DWORD count; RECT rects[200]; }` 的大小！

所以 `OutBuffer` 就是 `UpdateRects`。`sub_10020710` 大概是"从某处获取当前脏矩形列表并写入 OutBuffer"。

而 `sub_10021AC0` 是 `CopyRect(lprcDst, this+0x30)`，返回单个 RECT（用于填充 `OutBuffer[4]` 或 `v39`）。

### 复用的关键点

用户的思路是：现在有了 `bits` 像素数据指针（动态更新），需要**自己计算帧间差异**得到脏矩形，替代原来的脏矩形来源。

那么：
- `UpdateRects` 格式：`{count, rects[200]}`，正好对应 `OutBuffer` 的结构（3204 字节 = 4 + 200*16）！
- `sub_100144D0(Src, v5)` 中 `Src` 期望的格式就是 `{count, rects[]}`，`v5` 可以是 0（此时 `sub_10013B40` 只看 `Src`）或非 0（会额外加 `v5` 描述的矩形）

所以：
1. **需要更改的部分**：所有调用 `sub_10021AC0` / `sub_10020710` 产出脏矩形的地方（A、B、C、D 四处），换成用 `bits` 计算帧差得到 `UpdateRects`。
2. **可复用的函数**：
   - `sub_100144D0` / `sub_10014DB0`：不变，它们就是消费脏矩形的
   - `sub_10013B40`：不变，它解析 `{count, rects[]}` 格式
   - `sub_10021AC0`：**理论上可以复用**——它返回 `this+0x30` 处的 RECT，这个 RECT 很可能是当前帧/显示区域的边界（全屏矩形）。可以用它来作为"全屏兜底"或初始化 prev 时的全屏标记。
   - `sub_10020710`：**不能复用**，因为它就是原来的脏矩形来源，要替换掉。

但也要注意：`sub_10021AC0` 的 `this` 是哪个对象？从 `sub_100157C0` 调用看：
```c
sub_10021AC0((LPRECT)&OutBuffer[4]);   // 没有显式 this，ecx=?
```
`sub_10021AC0` 是 `__thiscall`，ecx 隐含传入。从前面的代码看，此时 ecx 应该是 `a1`（因为这是主函数，ecx 一直是 a1）。所以 `sub_10021AC0(a1, &OutBuffer[4])` 返回 `a1+0x30` 处的 RECT。

而 `sub_100144D0` 内部用 `this+240` 作为裁剪矩形，`a1+240 = a1+0xF0`。`a1+0x30` 和 `a1+0xF0` 不同。所以 `a1+0x30` 处的 RECT 是什么？可能是原始全屏矩形（`rc`），而 `a1+240` 是当前编码区域（可能已经过裁剪/缩放）。

让我再看 `sub_10013B40` 中：
```c
if ( !EqualRect(&rc1, (const RECT *)(v7 + 240)) || a3 != *(_DWORD *)(v7 + 256) )
```
这里 `sub_1000FF30(&rc1, &a3)` 获取当前源矩形和 bpp，与 `v7+240`（当前帧矩形）和 `v7+256`（当前 bpp）比较，不同则重建 DIB。

所以 `a1+240` 是**当前处理的帧矩形**，可能不是全屏。而 `a1+0x30` 才是"真正的全屏/桌面矩形"。

那么 `sub_10021AC0` 返回的 `a1+0x30` 就是**全屏矩形**，可作为兜底。

### 总结回答

**问题 1：需要更改函数的哪个部分？**

4 个位置（A/B/C/D），核心是**把产生脏矩形数据的两类调用替换为基于 `bits` 的帧差计算**：
- A/B：把 `sub_10021AC0` 产出单 RECT 的方式换成帧差产出 `UpdateRects`
- C/D：把 `sub_10020710(OutBuffer)` 换成帧差写入 `OutBuffer`

其余逻辑（循环、等待、帧率统计）不动。

**问题 2：能否复用原先脏矩形相关的函数？**

- `sub_100144D0` / `sub_10014DB0`：**完全复用**，它们消费 `{count, rects[]}`
- `sub_10013B40`：**完全复用**，它解析 `{count, rects[]}`
- `sub_10021AC0`：**可复用但不用于产出脏矩形**，改用它的返回值（`a1+0x30` 全屏 RECT）作为初始化/兜底全屏矩形；当帧差结果需要"全屏"时用它
- `sub_10020710`：**不可复用**，它就是原脏矩形数据来源，必须被帧差结果替代
- `sub_1000FF90`（`sub_10013B40` 末尾调用的发送函数）：不动

还有一个细节：`OutBuffer` 是 `_BYTE[3204]`，正好 `4 + 200*16 = 3204`。`memset(OutBuffer, 0, sizeof(OutBuffer))` 清零。所以直接把帧差结果写进 `OutBuffer`（`*(DWORD*)OutBuffer = count; memcpy(OutBuffer+4, rects, count*16)`）即可复用后续所有路径。

**关于 `v16`/`v18`（`sub_1000FE30` 返回值）**：
- 在 C/D 中 `sub_100144D0(OutBuffer, v16)` 的 `v16` 非 0，`sub_10013B40` 会额外尝试 `IntersectRect(..., v5)` 加矩形。如果不想让 `v5` 干扰帧差结果，可以：
  - 保持原样：`v5` 描述的矩形通常也是全屏/帧矩形子集，最终区域可能仍是帧差结果的超集，但不会漏
  - 传 0：更纯粹，但 `v16` 可能还携带编码格式等信息（`sub_10013B40` 用 `v5+4/v5+8/v5+16/v5+20/v5+24` 等多个字段），传 0 会跳过一大段逻辑（包括 YUV 转换、编码），这可能不是想要的
- 实际上 `v5` 的矩形分支只是**额外加一块区域**，不会移除帧差结果，所以**保持 `v16`

</details>

---

### [27] USER · 2026-11-13T23:03:26.924Z · FINISHED
附件：int __usercall sub_100157C0@eax(int a1@ecx,.txt (5508B)

**用户：**

目前有一像素数据指针bits，指针不变，该像素数据是动态更新的，改 sub_100157C0 时，需通过该像素数据计算脏矩形
1)需要更改函数的哪个部分？
2)能否复用部分/全部原先脏矩形相关的函数

---

### [28] ASSISTANT · 2026-11-13T23:03:26.918Z · FINISHED

<details><summary>思考</summary>

用户现在说：有一像素数据指针 bits，指针不变，动态更新。需要在 sub_100157C0 中通过该像素数据计算脏矩形。

问题：
1) 需要更改函数的哪个部分？
2) 能否复用部分/全部原先脏矩形相关的函数？

需要基于之前的分析。让我们梳理 sub_100157C0 中所有脏矩形相关的调用点：

1. 初始化分支：
```c
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);
sub_100144D0(OutBuffer, 0);
```

2. hHandle 事件分支：
```c
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
```

3. 超时/数据分支：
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

还有 a1+656 != 0 的路径：sub_10013870 / sub_10014DB0，这些不走 OutBuffer。

用户说“通过该像素数据计算脏矩形”，即需要帧差。bits 指针不变，动态更新。

关键点：
- bits 就是像素数据指针（可能是 CreateDIBSection 的 ppvBits），指针不变。
- 需要在每帧更新后比较 bits 与上一帧副本。

所以需要改的部分：
- 在每次使用脏矩形的点之前，加入帧差计算，生成 UpdateRects，替换 OutBuffer/Src 的内容。
- 更集中的做法：把“生成脏矩形”的逻辑封装成一个函数（替代 sub_10021AC0 和 sub_10020710 的输出），在三个调用点统一调用。

能复用原先脏矩形相关的函数吗？
- sub_10021AC0：只是 CopyRect(this+3)，获取的是固定矩形（可能是全屏/窗口矩形），不是动态脏矩形。可以复用其“获取边界矩形”的部分，但帧差需要自己算。
- sub_10020710：未给出实现，但从调用方式看，它把脏矩形列表填充到 OutBuffer（格式为 count + RECT[]），然后 sub_10013B40 解析。这个“填充 UpdateRects 格式”的功能可以保留/复用，只需要替换其内部脏矩形来源为帧差结果。
- sub_100144D0 / sub_10013B40：负责解析 Src（count + RECT[]）并编码，完全不用改。帧差生成的 UpdateRects 直接作为 Src 传入即可。
- sub_10023E70 / sub_10024010 / sub_10023F70 / sub_100219E0 / sub_10024170 等区域集合函数：这些是区域并集/边界/转链表的工具，如果帧差结果直接以 UpdateRects 传给 sub_10013B40，则 sub_10013B40 内部会调用这些函数。所以这些函数可以复用（实际上是被 sub_10013B40 复用）。

但有一个问题：sub_10020710 生成的 OutBuffer 格式是什么？从 sub_10013B40 看，Src 的格式是 count + RECT[]。OutBuffer 是 _BYTE[3204]，即 3204 字节。sizeof(UpdateRects) = 4 + 200*16 = 3204。完全吻合！所以 OutBuffer 就是 struct UpdateRects。sub_10020710 就是往 UpdateRects 里填充脏矩形。

所以用户完全可以写一个替代 sub_10020710 的函数，比如 sub_10020710_FrameDiff(OutBuffer)，内部用 bits 和 prev 计算帧差，填充 UpdateRects。

那么具体更改：

1) 需要更改的部分：
- 增加全局/上下文状态：prev buffer、valid 标志、尺寸。
- 替换三个脏矩形生成点：
  a) 初始化分支：改为调用帧差生成（但初始化时无 prev，应全屏或保持原样）。
  b) hHandle 分支：Src = 1; sub_10021AC0(&v39); 改为帧差生成到 Src + v39。
  c) 主循环超时分支：memset(OutBuffer); sub_10020710(OutBuffer); 改为帧差生成到 OutBuffer（或写一个 wrapper）。
- 在帧差生成后，把当前 bits 拷贝到 prev。
- 考虑 GdiFlush() 确保 bits 数据就绪。

2) 能复用的：
- sub_100144D0 / sub_10013B40：不改，直接接收 UpdateRects 格式的 Src。
- sub_10014DB0：同样接收 UpdateRects。
- sub_10020710 的调用位置可以保留，只需替换其实现（或用一个新函数替换调用），因为 OutBuffer 本身就是 UpdateRects 缓冲区。
- sub_10021AC0 可以不用，或作为“获取全屏矩形”的辅助（如果 bits 对应的矩形就是 this+3 的 RECT，可以用它取边界）。
- sub_10023E70/sub_10024010/sub_10023F70/sub_100219E0/sub_10024170：这些在 sub_10013B40 内部被调用，帧差结果传入后它们会继续工作，相当于复用。
- 注意：原 sub_10020710 可能还做了格式转换或裁剪，需要确认。如果它只是填充 UpdateRects，那直接替换即可。

还要注意 a1+656 != 0 的路径：sub_10013870(v21, v23) 和 sub_10014DB0(OutBuffer, v16)。sub_10013870 不接收脏矩形，它走事件通知；sub_10014DB0 接收 OutBuffer。所以如果 a1+656 != 0，超时分支的 sub_10014DB0(OutBuffer, v16) 也需要用帧差结果替换 OutBuffer。而 hHandle 分支的 sub_10013870 不涉及 OutBuffer，不需要改（但用户可能希望所有路径都走帧差）。

用户只要求改 sub_100157C0，所以集中在这个函数里。

具体建议：

**更改部分：**

1. 在函数开头/上下文增加：
```c
static BYTE* g_prevBits = NULL;
static int g_w = 0, g_h = 0, g_stride = 0, g_bpp = 0;
static BOOL g_prevValid = FALSE;
```
（或放在 a1 结构体扩展里）

2. 写一个辅助函数：
```c
// 返回 UpdateRects 格式，填充 pOut（大小 3204）
BOOL ComputeDirtyRects(void* pOut, BYTE* bits, int w, int h, int stride, int bpp);
```
内部：首次或尺寸变化时全屏，否则帧差；比较后 memcpy 到 prev。

3. 替换三个调用点：

**初始化分支（可选）**：
```c
// 原：
*(_DWORD *)OutBuffer = 1;
sub_10021AC0((LPRECT)&OutBuffer[4]);
sub_100144D0(OutBuffer, 0);
// 改为：
GdiFlush();
ComputeDirtyRects(OutBuffer, bits, w, h, stride, bpp); // 首次全屏
sub_100144D0(OutBuffer, 0);
```
但初始化时 prev 还没有，ComputeDirtyRects 会返回全屏，等价于原来的 sub_10021AC0 返回一个 RECT（但原 sub_10021AC0 返回的可能是窗口矩形，不一定是全屏）。所以更保守：初始化时保持原样，或也走帧差全屏。需要确认 bits 对应矩形。

**hHandle 分支**：
```c
// 原：
Src = 1;
sub_10021AC0(&v39);
sub_100144D0(&Src, 0);
// 改为：
GdiFlush();
ComputeDirtyRects(&Src, bits, w, h, stride, bpp); // Src 是 int，v39 在 Src 后，构成 UpdateRects
sub_100144D0(&Src, 0);
```
注意 Src 是 int（4 字节 count），v39 是 RECT（16 字节），但 UpdateRects 有 200 个 RECT，栈上 Src 后面只有 v39 一个 RECT 的位置吗？看栈布局：Src 在 [ebp-CD8h]，v39 在 [ebp-CD4h]，OutputString 在 [ebp-54h]。Src 到 OutputString 之间是 0xCD8 - 0x54 = 0xC84 = 3204 字节，正好 sizeof(UpdateRects)！所以 Src + v39 区域就是 3204 字节的 UpdateRects 缓冲区。原代码 Src=1，v39 填一个 RECT，其余未初始化但 count=1 只读一个。所以可以安全地往 &Src 填充完整 UpdateRects。

**超时/数据分支**：
```c
// 原：
memset(OutBuffer, 0, sizeof(OutBuffer));
if ( sub_10020710(OutBuffer) ) { ... }
// 改为：
GdiFlush();
BOOL hasDirty = ComputeDirtyRects(OutBuffer, bits, w, h, stride, bpp);
if ( hasDirty ) { ... }  // 或直接让 ComputeDirtyRects 返回 count>0
```
然后后续 sub_10014DB0(OutBuffer, v16) / sub_100144D0(OutBuffer, v16) 不变。

4. 在函数末尾清理 prev（可选）。

**复用部分：**

- `sub_100144D0` / `sub_10014DB0` / `sub_10013B40`：完全复用，输入格式不变（UpdateRects）。
- `sub_10020710`：可以保留调用位置，把实现替换为帧差；或直接替换调用为 ComputeDirtyRects。由于 sub_10020710 是独立函数，改它内部也可以，但用户说改 sub_100157C0，所以最好在 sub_100157C0 内替换调用。
- `sub_10021AC0`：可以不用。它返回固定 RECT，帧差需要动态结果。但如果需要获取 bits 对应的显示矩形（用于首次全屏/裁剪），可以复用。
- `OutBuffer` 缓冲区（3204 字节）：正好是 UpdateRects，复用。
- `Src` + `v39` 的栈区域：正好 3204 字节，复用。
- 区域集合工具函数（sub_10023E70 等）：在 sub_10013B40 内部继续被调用，相当于复用，但帧差结果已经是矩形列表，sub_10013B40 会再做一次 IntersectRect + 区域并集，这是必要的裁剪（与 this+240 求交），可复用。

**注意事项：**

- `bits` 指针不变，但内容动态更新。需要确认更新时机：是在 sub_100157C0 循环内由其他线程更新，还是本线程通过 sub_1000FF90 等写入？如果是其他线程，需要同步（临界区或 GdiFlush + 双缓冲）。sub_10013B40 里有 GdiFlush，说明 GDI 写入是异步的，比较前要 GdiFlush。
- 尺寸/stride/bpp 从哪里获取：从 BITMAPINFOHEADER 或 a1 结构体偏移。用户说 bits 指针不变，应该也有宽高信息。
- 零差异：UpdateRects.count = 0，sub_10013B40 会直接返回 0，不编码，这是期望行为。
- 初始化时 prev 未就绪，应返回全屏（count=1, rect = 0,0,w,h），保证第一帧完整。
- 如果 a1+656 != 0 路径的 sub_10013870 不走脏矩形（它走事件队列），帧差结果只对 sub_10014DB0/sub_100144D0 路径有效。用户可能需要确认是否所有路径都要帧差。sub_10013870 是另一条通知路径，可能由它自己的机制处理。如果用户只关心编码路径，改 OutBuffer/Src 即可。

现在组织回答。

问题1：需要更改函数的哪个部分？
- 三个脏矩形生成点（初始化分支、hHandle 分支、超时分支）
- 增加帧差状态和辅助函数
- 在比较前 GdiFlush，比较后更新 prev

问题2：能否复用部分/全部原先脏矩形相关的函数？
- 可以复用编码消费端：sub_100144D0、sub_10014DB0、sub_10013B40 完全不用改，因为 UpdateRects 格式就是它们期望的 Src。
- OutBuffer 和 Src+v39 的缓冲区就是 UpdateRects，复用。
- sub_10021AC0 可以不用（或仅用于获取边界矩形）。
- sub_10020710 可以被帧差函数替代，调用位置保留。
- sub_10013B40 内部的区域并集函数（sub_10024010 等）继续复用，做与 this+240 的裁剪。

还要指出：如果 sub_10020710 内部不仅仅是填 UpdateRects，还有别的副作用（比如获取编码格式、时间戳），需要保留那些副作用。从 sub_10013B40 看，Src 只提供 count + RECT[]，v5（v16）提供格式信息。所以 sub_10020710 可能只填 OutBuffer，不碰 v16。但不确定，需要确认。

回答要简洁明了，分点。

</details>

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

<details><summary>思考</summary>

用户问：如果使用 Hook 完全重写 `sub_100157C0`，该怎么做。也就是不修改原二进制，而是通过 Hook（如 detour/inline hook）接管 `sub_100157C0`，在 Hook 函数里实现同样的线程主循环逻辑，但脏矩形来源改为 `bits` 的帧差。

需要分析：
1. Hook 的可行性：`sub_100157C0` 是线程入口函数吗？从代码看它 `GetCurrentThreadId`、`GetThreadDesktop`，最后 `sub_1000EAB0(hObj)`，很像一个线程入口 `ThreadProc`。如果是 `CreateThread` 的入口，Hook 它需要在 `CreateThread` 之前 hook，或者 hook `CreateThread` 来替换入口函数。

2. 完全重写需要的上下文：`a1` 是 this 指针（`@ecx`），`a2@ebp`、`a3@edi` 是线程参数。这些参数来自 `CreateThread` 的 `lpParameter` 吗？`__usercall` 说明是自定义调用约定，ecx/ebp/edi 传参，很可能是线程启动 trampoline 设置的。

3. 重写的范围：需要复刻原函数的所有行为：
   - 获取桌面、`sub_1000E9A0`/`sub_1000EBE0` 检查
   - 从 `a1+424/428/432` 取句柄，`sub_10020930` 取第四个
   - `a1+656` 分支初始化
   - 帧率控制 `a1+212`、`a1+232`、`a1+416`
   - 主循环：`WaitForMultipleObjects`、`hHandle` 分支、`hEvent` 分支（H264 初始化）、超时分支
   - 退出逻辑：`sub_10011990`、帧率统计、`sub_1002FDC0`、`sub_1000EAB0`
   - 脏矩形：替换为 `bits` 帧差

4. 完全重写的风险：大量未文档化的 `sub_*` 函数，偏移依赖，调用约定（`__usercall` 用 ebp/edi 传参），直接重写很难保证一致。

5. 更现实的“完全重写”方式：**Hook `sub_100157C0` 入口，在 hook 中执行自己的线程循环，内部调用原函数的部分或全部逻辑**——但原函数是一个整体循环，无法只调用片段。所以要么完整复刻，要么采用“修补式 hook”：hook 内部调用点（`sub_100144D0`、`sub_10014DB0`、`sub_10020710`、`sub_10021AC0`），这属于“部分重写”。

用户明确说“若使用 hook 完全重写”，意思应该是：不修改原二进制代码，而是通过 hook 把 `sub_100157C0` 整个替换掉，用自己的实现。需要给出方案、Hook 点选择、需要的上下文获取方式、以及无法完全复刻的风险。

关键点：
- `sub_100157C0` 很可能是线程入口。Hook 方式：
  - 方式 A：Hook `CreateThread`/`_beginthreadex`，当 `lpStartAddress == sub_100157C0` 时，把入口替换为自己的函数。但原函数的 `a1@ecx, a2@ebp, a3@edi` 不是标准 `lpParameter`，说明线程启动前有 trampoline 设置寄存器。需要找到那个 trampoline。
  - 方式 B：Inline hook `sub_100157C0` 开头，跳转到自己的函数，保存原函数地址用于调用（但原函数是完整循环，调用它就没法改脏矩形了，除非再 hook 内部）。
  - 方式 C：Hook 内部的所有脏矩形产生点和消费点，即“部分重写”。

完全重写的核心难点：`a1` 结构体布局、`a2/a3` 来源、大量 `sub_*` 函数的签名和语义。没有这些信息，重写等于重新实现整个采集线程，风险极高。

应该给出：
1. Hook 点的选择（`CreateThread`/线程入口 trampoline/函数头 inline hook）
2. 重写函数需要复刻的骨架（基于原函数逐段翻译）
3. 脏矩形替换点
4. 需要的上下文/信息缺口
5. 风险与建议（完全重写 vs 最小 hook）

还需要注意 `__usercall sub_100157C0@<eax>(int a1@<ecx>, int a2@<ebp>, int a3@<edi>)`：返回 eax，参数 a1 在 ecx，a2 在 ebp，a3 在 edi。这是 IDA 识别的自定义调用约定。实际线程启动时，这些寄存器由启动代码设置。如果 hook 函数头，进入时这些寄存器已经就位，可以在汇编 stub 里保存并转成 C 调用。

给出一个可行的“完全重写”方案：用汇编 trampoline hook 函数头，保存 ecx/ebp/edi 和返回地址，跳到自己的 C 函数 `My_100157C0(a1, a2, a3)`，内部完整复刻原逻辑，脏矩形改为帧差。原函数不再执行（完全重写）。需要自己实现所有 `sub_*` 调用（直接调用原地址，因为它们没被 hook）。

这样其实还是调用大量原 `sub_*` 函数，只是主循环自己写。这是可行的，因为 `sub_*` 函数地址固定，可以直接按原签名调用。

需要列出重写时需要调用的原函数及其签名（从代码推断）：
- `sub_1000E9A0()`、`sub_1000EBE0(0)`
- `sub_10020930()`
- `sub_10021AC0(RECT*)`
- `sub_100144D0(Src, v5)`
- `sub_10013870(a3, a2)`
- `sub_1000FE30(a1)`
- `sub_10020710(OutBuffer)`
- `sub_10014DB0(cs, v16)`
- `sub_1000FFE0(a1)`
- `sub_100208E0()`
- `sub_10012480(v21, v23)`、`sub_10011F80(v22, v24)`
- `sub_10011990(&rc)`
- `sub_1002FDC0()`
- `sub_1000EAB0(hObj)`
- `WaitForMultipleObjects` 等 Win32

这些都可以直接调用原地址（如果没被 hook）。所以“完全重写主循环”是可行的，但需要正确处理 `__usercall` 的寄存器参数和调用约定。

还要注意 `sub_100144D0` 是 `__userpurge @<eax>(int a1@<ecx>, void *Src, int a3, char a4)`，调用时 `ecx` 传 `a1`，栈传 `Src/a3/a4`。在 C 里直接调用需要匹配调用约定，可能需要汇编 wrapper 或函数指针强制转换。

`sub_10013870` 原型 `void __thiscall sub_10013870(int this)` 但调用是 `sub_10013870(v21, v23)`，参数数量对不上，说明 IDA 识别有误或实际是多参数，需要小心。

`sub_10014DB0` 调用 `(LPCRITICAL_SECTION)OutBuffer` 作为第一参数，看起来是 `__thiscall` 或 `__fastcall`，需要确认。

给出方案时，要强调：
- 完全重写的可行性取决于能否正确调用这些 `sub_*`（调用约定、参数）
- 帧差模块独立
- 线程同步（bits 更新线程）
- 退出路径和资源清理必须完全一致，否则泄漏/崩溃

结构：
1. 结论：可行，但本质是“用 hook 替换主循环，内部继续调用原 sub_*”
2. Hook 点与 trampoline
3. 重写函数骨架（逐段）
4. 脏矩形替换
5. 需要处理的原函数调用约定
6. 信息缺口与风险

注意不要过度冗长，但需要足够具体。用中文。

</details>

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

<details><summary>思考</summary>

我们需要回答用户。用户给了字节码（sub_100157C0 的机器码）。问题：想在 sub_100157C0 中间插个 jmp，执行替换后的逻辑，然后跳回。可以使用 MASM (.asm)。需要给出方案/汇编代码。需要分析字节码，找到插入点，构造 trampoline？用户想要 hook 中间某处，替换脏矩形计算逻辑。需要具体地址/偏移。需要解析字节码，定位原函数中调用 sub_100144D0 / sub_10014DB0 的位置，以及 OutBuffer/Src 位置。需要从字节码中找出插入点。需要提供 MASM 汇编，可能用裸函数/汇编块，jmp 到替换逻辑再跳回。需要计算相对偏移，注意栈帧、寄存器状态。需要解释如何用 MASM 写 detour，保留上下文。需要给出具体字节序列和插入位置（基于给的字节码，函数起始偏移）。需要定位三个调用点，推荐在调用 sub_100144D0 之前插入 jmp 到自定义函数，让它填充 UpdateRects 缓冲区，然后返回继续原调用。需要知道调用约定：sub_100144D0 是 __userpurge，参数 a1@ecx, Src, a3, a4；调用处 `8D 4C 24 50 51 8B CE E8 68 EC FF FF` 等。需要解析。

我们需要给一个可操作方案。可能不需要精确到每个字节？用户要求“在中间插个jmp，执行替换后的逻辑，然后跳回，可以使用masm(.asm)”。应该提供 MASM 代码模板和插入点选择。需要根据字节码确定插入点偏移。让我们解析字节码开头。

字节码起始 sub_100157C0。列出指令和偏移：

0: B8 98 19 00 00          mov eax, 0x1998
5: E8 86 FC 01 00          call __chkstk? (0x100? 相对)
A: A1 04 85 5F 01          mov eax, dword ptr [0x15F8504] (security cookie)
F: 33 C4                   xor eax, esp
11: 89 84 24 94 19 00 00    mov [esp+0x1994], eax
18: 56                      push esi
19: 8B F1                   mov esi, ecx   ; esi = a1
1B: FF 15 D8 90 5E 01       call ds:[0x15E90D8] ; GetCurrentThreadId?
21: 50                      push eax
22: FF 15 40 96 5E 01       call ds:[0x15E9640] ; GetThreadDesktop
28: 89 44 24 2C             mov [esp+0x2C], eax ; hObj
2C: E8 AF 91 FF FF          call sub_1000E9A0
31: 85 C0                   test eax,eax
33: 75 11                   jne 0x46
35: 50                      push eax
36: E8 E5 93 FF FF          call sub_1000EBE0
3B: 83 C4 04                add esp,4
3E: 85 C0                   test eax,eax
40: 0F 84 15 04 00 00       je 0x45B (return)
46: 8B 86 A8 01 00 00       mov eax,[esi+0x1A8] ; a1+424
4C: 8B 8E AC 01 00 00       mov ecx,[esi+0x1AC] ; a1+428
52: 53                      push ebx
53: 55                      push ebp
54: 57                      push edi
55: 89 44 24 24             mov [esp+0x24], eax ; Handles
59: 89 4C 24 28             mov [esp+0x28], ecx ; hHandle
5D: E8 0E B1 00 00          call sub_10020930
62: 8B 96 B0 01 00 00       mov edx,[esi+0x1B0] ; a1+432
68: 33 FF                   xor edi,edi
6A: 39 BE 90 02 00 00       cmp [esi+0x290],edi ; a1+656
70: 89 44 24 2C             mov [esp+0x2C], eax ; v32
74: 89 54 24 30             mov [esp+0x30], edx ; hEvent
78: 74 09                   je 0x83
7A: 8B CE                   mov ecx,esi
7C: E8 2F E0 FF FF          call sub_10013870
81: EB 25                   jmp 0xA8
83: 8D 44 24 50             lea eax,[esp+0x50] ; &OutBuffer[4]? Wait stack after pushes: esp adjusted. 
87: 50                      push eax
88: 8D 8E B8 01 00 00       lea ecx,[esi+0x1B8] ; this for sub_10021AC0? a1+440?
8E: C7 44 24 50 01 00 00 00 mov dword ptr [esp+0x50],1 ; OutBuffer[0]? but esp changed by push, so original OutBuffer at esp+0x4C? Need careful.
96: E8 65 C2 00 00          call sub_10021AC0
9B: 57                      push edi
9C: 8D 4C 24 50             lea ecx,[esp+0x50] ; &OutBuffer? 
A0: 51                      push ecx
A1: 8B CE                   mov ecx,esi
A3: E8 68 EC FF FF          call sub_100144D0
A8: 8B 8E D4 00 00 00       mov ecx,[esi+0xD4] ; a1+212
AE: 3B CF                   cmp ecx,edi
B0: 89 7C 24 14             mov [esp+0x14],edi
B4: 74 0C                   je 0xC2
B6: B8 E8 03 00 00          mov eax,1000
BB: 99                      cdq
BC: F7 F9                   idiv ecx
BE: 89 44 24 14             mov [esp+0x14],eax ; v26
C2: 8B 2D DC 90 5E 01       mov ebp, ds:[0x15E90DC] ; GetTickCount
C8: 89 4C 24 34             mov [esp+0x34],ecx ; v34
CC: 89 7C 24 18             mov [esp+0x18],edi ; v27
D0: FF D5                   call ebp ; GetTickCount
D2: 39 BE A0 01 00 00       cmp [esi+0x1A0],edi ; a1+416
D8: 8B D8                   mov ebx,eax
DA: 89 5C 24 20             mov [esp+0x20],ebx ; v29
DE: 89 7C 24 10             mov [esp+0x10],edi ; v25
E2: 74 0C                   je 0xF0
E4: C7 86 E8 00 00 00 0A 00 00 00 mov dword ptr [esi+0xE8],0xA ; a1+232
F0: 8B FF                   mov edi,edi ; nop
F2: 8B 96 E8 00 00 00       mov edx,[esi+0xE8] ; timeout
F8: 52                      push edx
F9: 6A 00                   push 0
FB: 8D 44 24 2C             lea eax,[esp+0x2C] ; &Handles
FE: 50                      push eax
FF: 6A 04                   push 4
101: FF 15 90 91 5E 01       call ds:[0x15E9190] ; WaitForMultipleObjects
107: 8B 8E D4 00 00 00       mov ecx,[esi+0xD4]
10D: 39 4C 24 34             cmp [esp+0x34],ecx
111: 8B F8                   mov edi,eax
113: 89 7C 24 1C             mov [esp+0x1C],edi ; v28
117: 74 1C                   je 0x135
119: 85 C9                   test ecx,ecx
11B: C7 44 24 14 00 00 00 00 mov [esp+0x14],0
123: 74 0C                   je 0x131
125: B8 E8 03 00 00          mov eax,1000
12A: 99                      cdq
12B: F7 F9                   idiv ecx
12D: 89 44 24 14             mov [esp+0x14],eax
131: 89 4C 24 34             mov [esp+0x34],ecx
135: 83 7C 24 14 00          cmp dword ptr [esp+0x14],0
13A: 74 1E                   je 0x15A
13C: FF D5                   call ebp ; GetTickCount
13E: 2B C3                   sub eax,ebx
140: 3B 44 24 14             cmp eax,[esp+0x14]
144: 73 14                   jae 0x15A
146: FF D5                   call ebp
148: 8B 4C 24 14             mov ecx,[esp+0x14]
14C: 8D 14 0B                lea edx,[ebx+ecx]
14F: 2B D0                   sub edx,eax
151: 52                      push edx
152: FF 15 80 91 5E 01       call ds:[0x15E9180] ; Sleep
157: EB 97                   jmp 0xF0
159: ... (padding? 15A: E8 82 90 FF FF call sub_1000E9A0)
15A: E8 82 90 FF FF          call sub_1000E9A0
15F: 85 C0                   test eax,eax
161: 75 09                   jne 0x16C
163: 50                      push eax
164: E8 B8 92 FF FF          call sub_1000EBE0
169: 83 C4 04                add esp,4
16C: 85 FF                   test edi,edi
16E: 0F 84 4A 02 00 00       je 0x3BE
174: 8B 44 24 24             mov eax,[esp+0x24] ; Handles
178: 8B 3D BC 90 5E 01       mov edi,ds:[0x15E90BC] ; WaitForSingleObject
17E: 6A 00                   push 0
180: 50                      push eax
181: FF D7                   call edi
183: 85 C0                   test eax,eax
185: 0F 84 33 02 00 00       je 0x3BE
18B: 83 7C 24 1C 01          cmp dword ptr [esp+0x1C],1 ; v28 == 1
190: 0F 84 B6 01 00 00       je 0x34C
196: 8B 4C 24 28             mov ecx,[esp+0x28] ; hHandle
19A: 6A 00                   push 0
19C: 51                      push ecx
19D: FF D7                   call edi
19F: 85 C0                   test eax,eax
1A1: 0F 84 A5 01 00 00       je 0x34C
1A7: 83 7C 24 1C 03          cmp dword ptr [esp+0x1C],3 ; v28 == 3
1AC: 74 0D                   je 0x1BB
1AE: 8B 54 24 30             mov edx,[esp+0x30] ; hEvent
1B2: 6A 00                   push 0
1B4: 52                      push edx
1B5: FF D7                   call edi
1B7: 85 C0                   test eax,eax
1B9: 75 55                   jne 0x210 ; goto LABEL_28
1BB: 8B 44 24 30             mov eax,[esp+0x30]
1BF: 50                      push eax
1C0: FF 15 94 91 5E 01       call ds:[0x15E9194] ; ResetEvent
1C6: 8D BE 44 01 00 00       lea edi,[esi+0x144] ; a1+324 critical section
1CC: 57                      push edi
1CD: FF 15 CC 90 5E 01       call ds:[0x15E90CC] ; EnterCriticalSection
1D3: 8B CE                   mov ecx,esi
1D5: E8 E7 CA FF FF          call sub_10012480
1DA: 8B CE                   mov ecx,esi
1DC: E8 E0 C5 FF FF          call sub_10011F80
1E1: 85 C0                   test eax,eax
1E3: 57                      push edi
1E4: 75 16                   jne 0x1FC
1E6: FF 15 C8 90 5E 01       call ds:[0x15E90C8] ; LeaveCriticalSection
1EC: 68 C8 A1 5E 01          push offset L"InitialThreadProc InitH264 Failed!\n"
1F1: FF 15 9C 91 5E 01       call ds:[0x15E919C] ; OutputDebugStringW
1F7: E9 F5 FE FF FF          jmp 0xF0? Wait E9 F5 FE FF FF relative from 1FC? target = 1FC + 5 + 0xFFFFFEF5 = 0xF0? Let's compute: 0x1FC + 5 = 0x201; + (-0x10B) = 0xF6? Actually F5 FE FF FF = -0x10B. 0x201-0x10B=0xF6. Hmm maybe 0xF0? Not critical.
1FC: FF 15 C8 90 5E 01       call LeaveCriticalSection
202: FF D5                   call ebp ; GetTickCount
204: 89 44 24 20             mov [esp+0x20],eax ; v29
208: C7 44 24 10 00 00 00 00 mov [esp+0x10],0 ; v25
210: (LABEL_28)
210: 81 7C 24 1C 02 01 00 00 cmp dword ptr [esp+0x1C],0x102 ; v28 == 258
218: 75 13                   jne 0x22D
21A: 83 BE B4 01 00 00 00    cmp dword ptr [esi+0x1B4],0 ; a1+436
221: 74 0A                   je 0x22D
223: E8 F9 AE 00 00          call sub_100208E0
228: E9 C4 FE FF FF          jmp 0xF0? target maybe 0xF1? Let's compute later.
22D: 8B CE                   mov ecx,esi
22F: E8 3D A4 FF FF          call sub_1000FE30
234: 8B F8                   mov edi,eax ; v16
236: 85 FF                   test edi,edi
238: 74 0C                   je 0x246
23A: C7 44 24 18 01 00 00 00 mov [esp+0x18],1 ; v27=1
242: FF D5                   call ebp ; GetTickCount
244: 8B D8                   mov ebx,eax ; TickCount
246: 68 80 0C 00 00          push 0xC80 ; 3200? Wait memset size 3204? Here push 0xC80 = 3200? Actually OutBuffer[3204] = 0xC84. Let's see: `68 80 0C 00 00` = 0xC80 (3200). Then `8D 4C 24 54` lea ecx,[esp+0x54] ; after push, dest = OutBuffer? Then `6A 00` push 0; `51` push ecx; `C7 44 24 58 00...` mov [esp+0x58],0 ; OutBuffer[0]=0? Then `E8 B0 F8 01 00` call memset. Need check: push 0xC80 (size), lea ecx,[esp+0x54] after push? At 246 before push, esp state. OutBuffer at original [esp+0x40]? Let's map. At 246: push 0xC80 -> esp -=4. Then lea ecx,[esp+0x54] = original esp+0x50? Hmm OutBuffer likely at original esp+0x40, but after pushes? Need not exact.
24B: 8D 54 24 58             lea edx,[esp+0x58]
24F: 52                      push edx
250: E8 E8 AC 00 00          call sub_10020710
255: 83 C4 10                add esp,0x10
258: 85 C0                   test eax,eax
25A: 74 47                   je 0x2A3
25C: 83 BE 90 02 00 00 00    cmp dword ptr [esi+0x290],0 ; a1+656
263: 57                      push edi
264: 74 20                   je 0x286
266: 8D 44 24 50             lea eax,[esp+0x50]
26A: 50                      push eax
26B: 8B CE                   mov ecx,esi
26D: E8 6B F3 FF FF          call sub_10014DB0
272: BF 01 00 00 00          mov edi,1
277: 89 7C 24 18             mov [esp+0x18],edi
27B: FF D5                   call ebp
27D: 01 7C 24 10             add [esp+0x10],edi
281: E9 84 00 00 00          jmp 0x30A
286: 8D 4C 24 50             lea ecx,[esp+0x50]
28A: 51                      push ecx
28B: 8B CE                   mov ecx,esi
28D: E8 6B EA FF FF          call sub_100144D0
292: BF 01 00 00 00          mov edi,1
297: 89 7C 24 18             mov [esp+0x18],edi
29B: FF D5                   call ebp
29D: 01 7C 24 10             add [esp+0x10],edi
2A1: EB 67                   jmp 0x30A
2A3: 83 7C 24 18 00          cmp dword ptr [esp+0x18],0 ; v27
2A8: 75 62                   jne 0x30C
2AA: FF D5                   call ebp
2AC: 2B C3                   sub eax,ebx
2AE: 3B 86 E8 00 00 00       cmp eax,[esi+0xE8]
2B4: 76 56                   jbe 0x30C
2B6: 8B CE                   mov ecx,esi
2B8: E8 A0 A3 FF FF          call sub_1000FE30
2BD: 8D 54 24 4C             lea edx,[esp+0x4C]
2C1: 52                      push edx
2C2: 8B F8                   mov edi,eax ; v18
2C4: E8 74 AC 00 00          call sub_10020710
2C9: 83 C4 04                add esp,4
2CC: 85 C0                   test eax,eax
2CE: 74 24                   je 0x2F4
2D0: 83 BE 90 02 00 00 00    cmp [esi+0x290],0
2D7: 57                      push edi
2D8: 74 0E                   je 0x2E8
2DA: 8D 44 24 50             lea eax,[esp+0x50]
2DE: 50                      push eax
2DF: 8B CE                   mov ecx,esi
2E1: E8 F7 F2 FF FF          call sub_10014DB0
2E6: EB 0C                   jmp 0x2F4
2E8: 8D 4C 24 50             lea ecx,[esp+0x50]
2EC: 51                      push ecx
2ED: 8B CE                   mov ecx,esi
2EF: E8 09 EA FF FF          call sub_100144D0
2F4: 8B CE                   mov ecx,esi
2F6: E8 12 A5 FF FF          call sub_1000FFE0
2FB: C7 44 24 18 00 00 00 00 mov [esp+0x18],0
303: FF D5                   call ebp
305: 83 44 24 10 01          add [esp+0x10],1
30A: 8B D8                   mov ebx,eax
30C: 83 7C 24 1C 02          cmp dword ptr [esp+0x1C],2
311: 74 15                   je 0x328
313: 8B 54 24 2C             mov edx,[esp+0x2C]
317: 6A 00                   push 0
319: 52                      push edx
31A: FF 15 BC 90 5E 01       call ds:[0x15E90BC] ; WaitForSingleObject
320: 85 C0                   test eax,eax
322: 0F 85 B5 FD FF FF       jne 0xF0? Hmm target.
328: 8B 44 24 2C             mov eax,[esp+0x2C]
32C: 50                      push eax
32D: FF 15 94 91 5E 01       call ds:[0x15E9194] ; ResetEvent
333: E9 A5 FD FF FF          jmp 0xF0?
338: 8B 4C 24 28             mov ecx,[esp+0x28]
33C: 51                      push ecx
33D: FF 15 94 91 5E 01       call ResetEvent
343: 83 BE 90 02 00 00 00    cmp [esi+0x290],0
34A: 74 1D                   je 0x369
34C: 8B CE                   mov ecx,esi
34E: E8 4A DD FF FF          call sub_10013870
353: BF 01 00 00 00          mov edi,1
358: 89 7C 24 18             mov [esp+0x18],edi
35C: FF D5                   call ebp
35E: 01 7C 24 10             add [esp+0x10],edi
362: 8B D8                   mov ebx,eax
364: E9 74 FD FF FF          jmp 0xF0?
369: 8D 94 24 D4 0C 00 00    lea edx,[esp+0xCD4] ; &Src? Wait original Src at esp+0xCC4? after pushes? At this point esp has pushes? Let's compute: function esp? At 369 no pushes besides original? `8D 94 24 D4 0C 00 00` = lea edx,[esp+0xCD4]. `BF 01 00 00 00` mov edi,1. `52` push edx. `8D 8E B8 01 00 00` lea ecx,[esi+0x1B8]. `89 BC 24 D4 0C 00 00` mov [esp+0xCD4],edi. `E8 65 BF 00 00` call sub_10021AC0. `6A 00` push 0. `8D 84 24 D4 0C 00 00` lea eax,[esp+0xCD4]. `50` push eax. `8B CE` mov ecx,esi. `E8 64 E9 FF FF` call sub_100144D0. `89 7C 24 18` mov [esp+0x18],edi. `FF D5` call ebp. `01 7C 24 10` add [esp+0x10],edi. `8B D8` mov ebx,eax. `E9 33 FD FF FF` jmp 0xF0? This is hHandle branch at 0x34C? Wait we came from 0x190 je 0x34C. At 0x34C if a1+656 !=0? Actually 0x34C is `mov ecx,esi; call sub_10013870` if a1+656 !=0? Let's see 0x343 cmp [esi+0x290],0; 0x34A je 0x369. So if non-zero, call sub_10013870 at 0x34C. Else at 0x369 do Src=1, sub_10021AC0, sub_100144D0. Good. So hHandle branch insertion point is 0x369.

Then after loop: 0x3BE? `33 C0` at 0x3BE? Let's continue:
0x369 sequence ends at 0x381? Compute: 369 8D 94 24 D4 0C 00 00 (7 bytes) -> 370; BF 01 00 00 00 (5) -> 375; 52 (1) -> 376; 8D 8E B8 01 00 00 (6) -> 37C; 89 BC 24 D4 0C 00 00 (7) -> 383; E8 65 BF 00 00 (5) -> 388; 6A 00 (2) -> 38A; 8D 84 24 D4 0C 00 00 (7) -> 391; 50 (1) -> 392; 8B CE (2) -> 394; E8 64 E9 FF FF (5) -> 399; 89 7C 24 18 (4) -> 39D; FF D5 (2) -> 39F; 01 7C 24 10 (4) -> 3A3; 8B D8 (2) -> 3A5; E9 33 FD FF FF (5) -> 3AA. Then 0x3AA? `33 C0` at 0x3AA? Actually after jmp target 0xF0. Next bytes: from dump after E9 33 FD FF FF: `33 C0 39 86 90 02 00 00 75 21 ...` at 0x3AA. This is loop exit? Wait 0x3BE was target from 0x16E je 0x3BE. But dump shows 0x3AA `33 C0` etc. Need check because 0x16E je 0x3BE maybe target after loop. At 0x3AA maybe not reached? Actually the jump at 0x3A5 to 0xF0 goes back; then next bytes 0x3AA might be after loop but target 0x3BE? Hmm 0x16E `0F 84 4A 02 00 00` target = 0x174 + 0x24A = 0x3BE. So loop exit at 0x3BE. But 0x3AA code maybe part of hHandle branch? Let's recalc: At 0x34C `call sub_10013870` etc ends with jmp 0xF0 at maybe 0x364? Then 0x369 branch ends at 0x3A5 jmp 0xF0 (5 bytes) so next 0x3AA. 0x3AA bytes `33 C0 39 86 90 02 00 00 75 21 ...` This might be after loop? But 0x16E target 0x3BE, so 0x3AA is not target? Let's compute 0x3AA +? `33 C0` xor eax,eax; `39 86 90 02 00 00` cmp [esi+0x290],eax; `75 21` jne 0x3D3; `8D 4C 24 3C` lea ecx,[esp+0x3C]; `89 44 24 3C` mov [esp+0x3C],eax; `89 44 24 40`; `B8 01...`; `51`; `8B CE`; `89 44 24 48`; `89 44 24 4C`; `E8 E8 BD FF FF` call sub_10011990? This is exit path if a1+656==0. So 0x3AA is start of exit code, reached from loop exit? Wait 0x16E je 0x3BE; if v14==0, jump to 0x3BE, which is inside this exit code? Let's compute 0x3BE: 0x3AA + 0x14 = 0x3BE. At 0x3AA sequence:
0x3AA 33 C0 (2)
0x3AC 39 86 90 02 00 00 (6) -> 0x3B2
0x3B2 75 21 (2) -> 0x3B4; target 0x3D5? 0x3B4+0x21=0x3D5.
0x3B4 8D 4C 24 3C (4) -> 0x3B8
0x3B8 89 44 24 3C (4) -> 0x3BC
0x3BC 89 44 24 40 (4) -> 0x3C0
0x3C0 B8 01 00 00 00 (5) -> 0x3C5
0x3C5 51 (1) -> 0x3C6
0x3C6 8B CE (2) -> 0x3C8
0x3C8 89 44 24 48 (4) -> 0x3CC
0x3CC 89 44 24 4C (4) -> 0x3D0
0x3D0 E8 E8 BD FF FF (5) -> 0x3D5
So 0x3BE is `89 44 24 40` middle of instruction! That can't be target. Maybe my 0x16E target calculation wrong: `0F 84 4A 02 00 00` at 0x16E: next instruction 0x174; +0x24A = 0x3BE. Yes. But if target is 0x3BE, it lands in middle of `mov [esp+0x40],eax`? That seems odd. Wait maybe bytes from 0x3AA in dump not aligned as I thought due to earlier mis-size. Let's re-evaluate 0x34C branch length; maybe jmp at 0x364 has different bytes. Dump segment: after `... 8B CE E8 4A DD FF FF BF 01 00 00 00 89 7C 24 18 FF D5 01 7C 24 10 8B D8 E9 74 FD FF FF 8D 94 24 D4 0C 00 00 ...` So 0x34C `8B CE` (2) -> 0x34E; `E8 4A DD FF FF` (5) -> 0x353; `BF 01 00 00 00` (5) -> 0x358; `89 7C 24 18` (4) -> 0x35C; `FF D5` (2) -> 0x35E; `01 7C 24 10` (4) -> 0x362; `8B D8` (2) -> 0x364; `E9 74 FD FF FF` (5) -> 0x369. So branch ends at 0x369, not 0x364. Then hHandle else starts at 0x369. Good. Then hHandle else sequence length: from 0x369 to jmp at? `8D 94 24 D4 0C 00 00` 7 -> 0x370; `BF 01 00 00 00` 5 -> 0x375; `52` -> 0x376; `8D 8E B8 01 00 00` 6 -> 0x37C; `89 BC 24 D4 0C 00 00` 7 -> 0x383; `E8 65 BF 00 00` 5 -> 0x388; `6A 00` 2 -> 0x38A; `8D 84 24 D4 0C 00 00` 7 -> 0x391; `50` -> 0x392; `8B CE` -> 0x394; `E8 64 E9 FF FF` -> 0x399; `89 7C 24 18` -> 0x39D; `FF D5` -> 0x39F; `01 7C 24 10` -> 0x3A3; `8B D8` -> 0x3A5; `E9 33 FD FF FF` -> 0x3AA. So 0x3AA is next. Then exit code at 0x3AA as above. But 0x16E target 0x3BE? That might be within `E8 E8 BD FF FF`? Let's compute exit code: 0x3AA `33 C0`; 0x3AC `39 86 90 02 00 00`; 0x3B2 `75 21`; 0x3B4 `8D 4C 24 3C`; 0x3B8 `89 44 24 3C`; 0x3BC `89 44 24 40`; 0x3C0 `B8 01 00 00 00`; 0x3C5 `51`; 0x3C6 `8B CE`; 0x3C8 `89 44 24 48`; 0x3CC `89 44 24 4C`; 0x3D0 `E8 E8 BD FF FF`; 0x3D5 ... So 0x3BE is second byte of `89 44 24 40`? 0x3BC: 89 44 24 40, bytes at 0x3BC=89, 0x3BD=44, 0x3BE=24, 0x3BF=40. Target 0x3BE = 0x24, invalid. Maybe `0F 84 4A 02 00 00` at 0x16E target is 0x3BE but maybe function bytes differ at 0x16E? Let's re-evaluate from 0x15A:
0x15A E8 82 90 FF FF (5) -> 0x15F
0x15F 85 C0 (2) -> 0x161
0x161 75 09 (2) -> 0x163; target 0x16C
0x163 50 (1) -> 0x164
0x164 E8 B8 92 FF FF (5) -> 0x169
0x169 83 C4 04 (3) -> 0x16C
0x16C 85 FF (2) -> 0x16E
0x16E 0F 84 4A 02 00 00 (6) -> 0x174; target = 0x174+0x24A=0x3BE. Hmm. Could be target 0x3BE but maybe there is an instruction boundary at 0x3BE? Wait maybe my 0x34C branch length differs because `E9 74 FD FF FF` target not 0x369 but 0x364? Relative -0x28C? 0x369+? Let's compute E9 74 FD FF FF: at 0x364? Wait instruction E9 at 0x364 maybe? Let's recalc from 0x34C carefully using dump bytes:
At 0x34C bytes: `8B CE E8 4A DD FF FF BF 01 00 00 00 89 7C 24 18 FF D5 01 7C 24 10 8B D8 E9 74 FD FF FF`
Offsets:
34C: 8B CE (2) -> 34E
34E: E8 4A DD FF FF (5) -> 353
353: BF 01 00 00 00 (5) -> 358
358: 89 7C 24 18 (4) -> 35C
35C: FF D5 (2) -> 35E
35E: 01 7C 24 10 (4) -> 362
362: 8B D8 (2) -> 364
364: E9 74 FD FF FF (5) -> 369. Yes.

Then 0x369 hHandle else sequence as above ends at 0x3A5 E9 33 FD FF FF -> 0x3AA. So exit code at 0x3AA. Then target 0x3BE is middle. Could 0x3AA exit code start at 0x3AA, and 0x3BE could be `24 40 B8 01...` no. Maybe `0F 84 4A 02 00 00` target is 0x3BE but there is another copy? Wait 0x16E target maybe should be 0x3B4? Let's calculate: `0F 84 4A 02 00 00` relative 0x24A. If instruction at 0x16E, next=0x174, +0x24A=0x3BE. If instruction at 0x170? no. Maybe dump at 0x3AA includes `33 C0 39 86 90 02 00 00 75 21 8D 4C 24 3C 89 44 24 3C 89 44 24 40 B8 01 00 00 00 51 8B CE 89 44 24 48 89 44 24 4C E8 E8 BD FF FF FF D5...` Note after `E8 E8 BD FF FF` at 0x3D0, next 0x3D5 is `FF D5` (call ebp). Wait there is `FF D5` right after call. So exit code maybe at 0x3AA: xor eax,eax; cmp [esi+0x290],eax; jne 0x3D3? 0x3B2+2+0x21 = 0x3D5. So if a1+656 !=0, jump to 0x3D5 (call ebp). If ==0, execute `lea ecx,[esp+0x3C]; mov [esp+0x3C],eax; mov [esp+0x40],eax; mov eax,1; push ecx; mov ecx,esi; mov [esp+0x48],eax; mov [esp+0x4C],eax; call sub_10011990`. Then at 0x3D5 call ebp. So exit code starts 0x3AA. Then 0x16E target 0x3BE is indeed middle of `mov [esp+0x40],eax`? Wait 0x3BC `89 44 24 40`; 0x3BE is `24 40`. That would be bad. Maybe I misread dump at 0x3AA: it says `33 C0 39 86 90 02 00 00 75 21 8D 4C 24 3C 89 44 24 3C 89 44 24 40 B8 01 00 00 00 51 8B CE 89 44 24 48 89 44 24 4C E8 E8 BD FF FF FF D5...` Note after `89 44 24 40` there is `B8 01 00 00 00` not `89 44 24 40 B8...`. Yes.

Could `0x3BE` target correspond to `89 44 24 40` if instruction start at 0x3BC, not 0x3BE. Maybe `0F 84 4A 02 00 00` target is 0x3BC if relative 0x248? But bytes `4A 02` = 0x24A. Hmm.

Not critical for answer; we can advise using disassembler/IDA to get exact offsets. But user expects concrete MASM. Need provide a robust approach using inline hook in the function: choose insertion at each call site before `call sub_100144D0` and patch with `jmp`. Since we have bytecode, we can compute offsets and write MASM. Need decide strategy.

Alternative simpler: patch the function at entry with a jump to a custom assembly that calls original? But user specifically "在中间插个jmp，执行替换后的逻辑，然后跳回". Could insert at a central point after `sub_10020710` returns? Better: hook `sub_10020710` itself? But user wants in sub_100157C0. We can insert jmp right after `memset` and before `call sub_10020710`, to replace the call to sub_10020710 with our own dirty rect computation, then continue at the original call? But need fill OutBuffer. Could insert at 0x246 before memset? We can replace `call sub_10020710` with `call MyComputeDirty` and adjust? But need also for hHandle branch and initial branch. Maybe best: write a detour function `MyComputeDirty` and patch the three call sites to call it instead of original dirty sources? But user wants jmp.

Need provide MASM skeleton:

```asm
.386
.model flat, stdcall
option casemap:none

extern g_bits:DWORD
extern g_width:DWORD
extern g_height:DWORD
extern g_stride:DWORD
extern g_bpp:DWORD
extern g_prev:DWORD
extern g_valid:DWORD

.code
; 输入：ecx = a1? 输出：edi/eax? 保持寄存器? 
; 自定义函数：填充 UpdateRects 到 [esp+...] 或 edx 指向
MyDirtyHook proc
    ; 保存所有可能被破坏的寄存器
    pushad
    ; 获取参数：根据插入点，缓冲区指针在 edx/eax/ecx 或栈上
    ; 这里示例：假设 edx = UpdateRects*
    ...
    popad
    ; 跳回原位置
    jmp g_return_addr
MyDirtyHook endp
```

But need concrete. We can provide two options:
1. Hook at `sub_10020710` call site (0x250) and hHandle branch at 0x38? Actually hHandle branch at 0x369 constructs Src and calls sub_10021AC0 then sub_100144D0. We can insert jmp at 0x369 (or before sub_10021AC0) to fill Src from bits, skip sub_10021AC0. Then jump back to call sub_100144D0. Need patch length enough for jmp (5 bytes) and possibly NOP. At 0x369 sequence starts `8D 94 24 D4 0C 00 00` (7 bytes) lea edx,[esp+0xCD4]. We can replace first 5 bytes with `jmp MyHHandleDirty` and NOP 2. MyHHandleDirty will fill `[esp+0xCD4]`? Need account for ESP at that point. At 0x369, esp is original function esp? At that point after loop, pushes? Let's compute function stack: entry esp = E. `mov eax,0x1998; call __chkstk` may adjust. Actually __chkstk doesn't change esp? It probes. Then pushes esi, ebx, ebp, edi. Let's compute local layout from IDA: OutBuffer at [ebp-195Ch], Src at [ebp-CD8h], v39 at [ebp-CD4h]. But no ebp frame in machine code? The compiler uses esp-relative, IDA uses ebp. In function, after prologue `push esi` only? Wait bytecode: `56` push esi; no `push ebp; mov ebp,esp`. It uses esp-relative. IDA's ebp is likely original esp before push esi? It references [esp+...] with changing esp. So at 0x369, after loop, esp is after pushes ebx, ebp, edi? At 0x52 push ebx, 0x53 push ebp, 0x54 push edi. Also earlier push esi. So esp = E - 16? Actually entry E, then call __chkstk? `mov eax,0x1998; call __chkstk` may subtract? __chkstk in MSVC: `sub esp, eax`? Actually __chkstk (or __alloca_probe) is called after mov eax,size; it adjusts esp by size and probes. So after call, esp = E - 0x1998. Then push esi -> E-0x199C? Wait call __chkstk returns with esp unchanged? Standard `__chkstk` does `sub esp, eax`? Actually `__chkstk` is called with eax=size, it does `sub esp,eax`? Let's recall MSVC: `mov eax, 0x1998; call __chkstk` where __chkstk subtracts eax from esp? Actually __chkstk probes stack and does `sub esp, eax`? The caller doesn't `sub esp` after. Yes __chkstk adjusts esp. So local frame allocated. Then push esi (4), later push ebx, ebp, edi (12). At 0x369, esp = E - 0x1998 - 4 - 12? But IDA references [esp+0xCD4] for Src. At 0x369, lea edx,[esp+0xCD4]. That is the address of Src? In IDA, Src at [ebp-0xCD8]. With esp relative, if esp = ebp - 0x1998? Hmm not important: the instruction itself computes address; we can hook and use same address by executing `lea edx,[esp+0xCD4]` in our function? But our function will have different stack. We can pass the address via a register or compute based on saved esp.

Simpler: at insertion point, we can preserve `esp` and use the original code's `lea edx,[esp+0xCD4]` by jumping to a small stub that first executes the displaced instructions then calls our fill. But if we jump before `lea edx`, we can in our hook do `lea edx,[esp+0xCD4]`? In hook, esp is original esp minus return address (because jmp not call). Actually jmp doesn't push return; so esp at hook entry = original esp at 0x369. So `lea edx,[esp+0xCD4]` works exactly! Great. Similarly for 0x286 `lea ecx,[esp+0x50]` etc. So we can write hook that uses same esp-relative addresses, fill buffer, then jump back to original after displaced instructions. Need save/restore registers.

Need choose insertion points and lengths. We need give MASM code for one or all. Could give generic pattern and one concrete example; user can replicate. Need mention use `VirtualProtect` to patch, and absolute jmp via `jmp dword ptr [g_...]`? In MASM, to jmp from patched location to hook, use `E9 rel32`. Since hook may be far, we can place a 5-byte `jmp rel32`; MASM can compute if linked same module? If hook in same DLL, rel32 likely within range. For external, use `FF 25` absolute indirect (6 bytes) or `push imm32; ret` (6 bytes). But we need patch length >=5/6. At 0x369 we have 7 bytes, can use 6-byte `FF 25 addr` and NOP. At 0x286 we have `8D 4C 24 50` (4) + `51` (1) + `8B CE` (2) + `E8...` (5). Could patch at 0x286 with 5-byte jmp and NOP? Need not overwrite call. At 0x286 bytes `8D 4C 24 50 51 8B CE E8...`; 5-byte jmp replaces `lea ecx,[esp+0x50]; push ecx` partially? Actually first 5 bytes: `8D 4C 24 50` (4) + `51` (1). If we replace with jmp, we skip lea and push. Our hook can do both then jump to 0x28B (`mov ecx,esi`). That's good. At 0x266 `8D 44 24 50 50 8B CE E8...` similarly for sub_10014DB0 path. At 0x2B? second sub_10020710 path at 0x2C4 call. Could hook before `call sub_10020710` at 0x2C4? Replace `E8 74 AC 00 00` with call to our function? But need fill OutBuffer and return eax. We can simply replace the `call sub_10020710` with `call MyComputeDirty_OutBuffer_2`? But need pass buffer address. At 0x2B8 `call sub_1000FE30` returns v18 in eax; 0x2BD `lea edx,[esp+0x4C]`; 0x2C1 `push edx`; 0x2C2 `mov edi,eax`; 0x2C4 `call sub_10020710`. So before call, edx has buffer ptr? Actually push edx then call; sub_10020710 takes buffer at [esp+4] after call. If we replace call with our function, it can read [esp+4] as buffer. Good. But there are two sub_10020710 calls: at 0x250 with buffer `[esp+0x58]` after push; at 0x2C4 with buffer `[esp+?]`. We can patch both calls to a wrapper that computes frame diff and returns count>0. But wrapper needs know buffer pointer from stack. It can do `mov eax,[esp+4]` (after call return address, argument at esp+4) because call pushes return. Then fill UpdateRects at eax. Return 1 if count>0 else 0. That is clean and doesn't require jmp back? But user specifically wants jmp. We can propose replacing `call sub_10020710` with `call MyComputeDirty` (5-byte E8). That is simpler and safe: same length, no jump back needed because call returns to next instruction. But user said "在中间插个jmp，执行替换后的逻辑，然后跳回". Maybe they want a detour. We can offer both: call replacement is cleaner; if insist jmp, use jmp stub.

Need answer questions 1) which parts change, 2) can reuse original functions. We already answered in previous, but now with bytecode, need give concrete offsets and MASM. We should provide a concrete MASM hook at the call sites.

Let's formulate final answer:

- From bytecode, three dirty sources:
  - 0x83–0xA3 initial: `OutBuffer[0]=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0)`
  - 0x246–0x2A1 main: `memset(OutBuffer,0,0xC80? 3204); if (sub_10020710(OutBuffer)) { ... sub_10014DB0/144D0(OutBuffer,v16) ... }`
  - 0x369–0x3A5 hHandle: `Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0)`
- Also 0x2B6–0x2EF retry path uses `sub_10020710` into `[esp+0x4C]` and then `sub_10014DB0/144D0`.
- To use `bits`, simplest: replace calls to `sub_10020710` with `MyComputeDirty`, and replace the hHandle `sub_10021AC0` block with `MyComputeDirty` into `Src` buffer. For initial branch, do full-screen or call `MyComputeDirty` with prev invalid -> full screen.

Need give MASM code for `MyComputeDirty`:

```asm
; int __cdecl MyComputeDirty(struct UpdateRects *ur)
; 参数：调用时 [esp+4] = ur
; 返回：eax = count (非0表示有脏区)
MyComputeDirty proc
    push ebx
    push esi
    push edi
    push ebp
    ; 获取参数
    mov edi, [esp+20] ; after 4 pushes, original [esp+4] -> [esp+20]
    ; 调用 C 函数 ComputeDirtyRects(ur, g_bits, g_prev, width, height, stride, bpp, &g_valid)
    ; 这里可以直接 call C 实现
    push offset g_valid
    push g_bpp
    push g_stride
    push g_height
    push g_width
    push g_prev
    push g_bits
    push edi
    call CComputeDirtyRects
    add esp, 32
    ; 返回值 eax = count
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
MyComputeDirty endp
```

Need ensure C function updates prev and valid. It returns count.

Then patch:
- 0x250 call sub_10020710 (5 bytes) -> `E8 rel32` to MyComputeDirty. This replaces first main path. Buffer pointer is pushed at 0x24F: `lea edx,[esp+0x58]; push edx; call sub_10020710`. After call, `add esp,0x10` at 0x255 cleans 4 args? Wait push 0xC80 (size), lea ecx; push ecx; mov [esp+0x58],0; call memset; then at 0x24B lea edx,[esp+0x58]; push edx; call sub_10020710; add esp,0x10. Let's examine stack: At 0x246 push 0xC80 (size), lea ecx,[esp+0x54] (dest after push), push 0 (value), push ecx (dest), mov [esp+0x58],0 (maybe OutBuffer[0]), call memset. After memset, esp has push 0xC80? Actually call memset pushes return, then callee cleans? No cdecl? memset is cdecl, caller `add esp,0x10` at 0x255 cleans 4 args: 0xC80, 0, dest? Wait 3 args = 12 bytes, but add esp,0x10 = 16. There was also maybe one more. Let's not worry. At 0x24B lea edx,[esp+0x58]; push edx; call sub_10020710. So before call, stack top = buffer pointer. After call returns, caller at 0x255 `add esp,0x10` cleans buffer pointer plus other? Actually sub_10020710 likely __userpurge? It may clean? Hmm at 0x255 add esp,0x10 suggests 4 dwords: maybe pushes from memset? Wait after memset at 0x250, `add esp,0x10` cleans memset args (0xC80,0,dest,?) and also the push edx? Let's trace: 0x246 push 0xC80; 0x24B lea edx,[esp+0x58] (address relative to current esp after push); 0x24F push edx; 0x250 call sub_10020710. But where is memset call? Wait `E8 B0 F8 01 00` at 0x246? Let's re-read bytes: `68 80 0C 00 00 8D 4C 24 54 6A 00 51 C7 44 24 58 00 00 00 00 E8 B0 F8 01 00 8D 54 24 58 52 E8 E8 AC 00 00 83 C4 10`. Ah I misordered: at 0x246 `push 0xC80`; 0x24B `lea ecx,[esp+0x54]`; 0x24F `push 0`; 0x251 `push ecx`; 0x252 `mov [esp+0x58],0`; 0x25A `call memset` (E8 B0 F8 01 00); 0x25F `lea edx,[esp+0x58]`; 0x263 `push edx`; 0x264 `call sub_10020710` (E8 E8 AC 00 00); 0x269 `add esp,0x10`. So memset args: push size 0xC80, push 0, push dest, mov [esp+0x58],0? Wait cdecl memset(dest,0,size): push size, push 0, push dest. So `push 0xC80` = size; `push 0` = value; `push ecx` = dest. call memset. Then add? After memset, stack has 3 args (12 bytes). Then `lea edx,[esp+0x58]`? But esp still has args. Then `push edx` (buffer) and call sub_10020710. After call, `add esp,0x10` cleans 4 dwords: buffer + 3 memset args? Yes. So sub_10020710 is probably __cdecl with one arg? Actually after call, add esp,0x10 removes 4 dwords: one buffer + three leftover? But memset args should have been cleaned after memset? Wait cdecl caller cleans after memset, but here no add before sub_10020710. So they left memset args on stack? That would mean sub_10020710 sees args at [esp+4]? Hmm maybe `sub_10020710` is __userpurge and expects extra? Let's not overanalyze. At 0x263 push edx is buffer; call sub_10020710. After call, `add esp,0x10` cleans 16 bytes: buffer (4) + previous three pushes (12) from memset? That means memset did not clean? Actually maybe `memset` is not cdecl? It is cdecl, callee doesn't clean. So caller must clean. But they combine clean at 0x269. So sub_10020710's argument is at [esp+4]? At call, stack top after push edx = buffer; call pushes return; inside sub_10020710, [esp+4] = buffer. Good. Previous memset args are below buffer. So MyComputeDirty can read [esp+4] as buffer. It must not clean stack; original `add esp,0x10` at 0x269 will clean. Great.

Thus replacing `E8 E8 AC 00 00` at 0x264 with call MyComputeDirty works; return eax count; original `add esp,0x10` unchanged; test eax at 0x26A? Wait 0x269 add esp,0x10; 0x26C? Actually after call at 0x264, next 0x269 add esp,0x10; 0x26C? `85 C0` test eax,eax at 0x26C? Let's see dump: `... E8 E8 AC 00 00 83 C4 10 85 C0 74 47` So yes after call, add esp,0x10, test eax. Perfect.

Second call at 0x2C4: `E8 74 AC 00 00`; before it at 0x2C1 push edx; call; after call at 0x2C9 add esp,4; test eax. So replace call with MyComputeDirty; it reads [esp+4]. After return, caller add esp,4 cleans buffer. Good.

For hHandle branch at 0x369: we need fill `Src` at [esp+0xCD4]. The original block:
0x369 lea edx,[esp+0xCD4]
0x370 mov edi,1
0x375 push edx
0x376 lea ecx,[esi+0x1B8]
0x37C mov [esp+0xCD4],edi
0x383 call sub_10021AC0
0x388 push 0
0x38A lea eax,[esp+0xCD4]
0x391 push eax
0x392 mov ecx,esi
0x394 call sub_100144D0
0x399 mov [esp+0x18],edi
...
We can patch at 0x369 with `jmp MyHHandleStub` (5 bytes) and NOP 2 (since first instruction 7 bytes). Stub:
- At entry, esp = original esp at 0x369. We need fill `[esp+0xCD4]` as UpdateRects via MyComputeDirty. Then set edi=1? Original after block sets edi=1 later at 0x399. Actually at 0x370 `mov edi,1` is before push. At 0x399 `mov [esp+0x18],edi` uses edi=1. So stub should set edi=1 before jumping to 0x388? Let's see after original block, at 0x388 `push 0`; 0x38A lea eax,[esp+0xCD4]; 0x391 push eax; 0x392 mov ecx,esi; 0x394 call sub_100144D0. So we can jump to 0x388 after filling buffer and setting edi=1. Need preserve esi? esi = a1, unchanged. So stub:
```asm
MyHHandleStub:
    pushad
    lea edi, [esp+0x20+0xCD4]? Wait pushad changes esp by 32. Better use ebp or compute before pushad. 
```
Simpler: don't pushad; save only regs we use. We can use eax, ecx, edx; preserve ebx, esi, edi, ebp? Original expects esi=a1, edi will be set to 1. We can do:
```asm
MyHHandleStub:
    push eax
    push ecx
    push edx
    ; buffer = esp + 12 + 0xCD4? At entry esp = E. After 3 pushes esp=E-12. Original buffer address = E+0xCD4. So = esp+12+0xCD4 = esp+0xCE0.
    lea eax, [esp+0xCE0]
    push eax
    call MyComputeDirty
    add esp,4
    pop edx
    pop ecx
    pop eax
    mov edi,1
    ; 跳到原 0x388，即 push 0
    jmp g_hHandle_after_fill ; address = base+0x388
```
But MyComputeDirty expects [esp+4] = buffer if called normally. We push eax; call; inside MyComputeDirty [esp+4] = buffer. Good. After call, add esp,4 cleans. Return eax count. If count==0, original code would still call sub_100144D0 with Src count=0, which sub_10013B40 will skip encoding. That's fine. But original hHandle branch always increments v25 and sets TickCount etc. It will count frame even if no dirty. Could optionally skip call, but not necessary.

Need ensure `MyComputeDirty` preserves esi? It will push/pop. Stub uses edi=1; original at 0x399 expects edi=1. Good.

What about initial branch at 0x83? It calls sub_10021AC0 before first frame; prev invalid -> MyComputeDirty returns full screen. We can patch 0x83 similarly or leave original (it returns some RECT). Since first frame should be full screen, better patch. At 0x83: `8D 44 24 50` lea eax,[esp+0x50]; `50` push eax; `8D 8E B8 01 00 00` lea ecx,[esi+0x1B8]; `C7 44 24 50 01...` mov [esp+0x50],1; `E8 65 C2 00 00` call sub_10021AC0; `57` push edi; `8D 4C 24 50` lea ecx,[esp+0x50]; `51` push ecx; `8B CE` mov ecx,esi; `E8 68 EC FF FF` call sub_100144D0. We can patch at 0x83 with 5-byte jmp and NOP? First instruction 4 bytes + push 1 = 5. Stub:
- entry esp = original E at 0x83.
- Need fill OutBuffer at [esp+0x50]? Let's compute: original `lea eax,[esp+0x50]` then push eax; then later `lea ecx,[esp+0x50]` after push? Actually after push, esp decreased by 4, so second lea ecx,[esp+0x50] = original E -4 +0x50 = E+0x4C. Hmm OutBuffer maybe at E+0x4C? IDA OutBuffer [ebp-195C], but esp relative at this point. The code sets `OutBuffer[0]=1` at `mov [esp+0x50],1` after push? At 0x88 `lea ecx,[esi+0x1B8]` no stack change. At 0x8E `mov [esp+0x50],1`: after push eax at 0x87, esp=E-4. So [esp+0x50] = E+0x4C. Then call sub_10021AC0 with push eax (E-8?) Wait 0x83 lea eax,[esp+0x50] = E+0x50? At 0x83, esp=E. So eax=E+0x50. 0x87 push eax -> esp=E-4. 0x88 lea ecx,[esi+0x1B8]. 0x8E mov [esp+0x50],1 -> address = (E-4)+0x50 = E+0x4C. That's OutBuffer[0]? Then call sub_10021AC0 at 0x96 with arg? It expects this=ecx, lprcDst? Wait sub_10021AC0(const RECT* this, LPRECT lprcDst). The push eax at 0x87 is lprcDst = E+0x50. But later mov [esp+0x50] writes E+0x4C, not E+0x50. Maybe because push changed esp, [esp+0x50] = E+0x4C, which is 4 bytes before lprcDst. This could be OutBuffer[0] at E+0x4C, and RECT at E+0x50. So OutBuffer starts at E+0x4C? Then `OutBuffer[0]=1` at E+0x4C, and RECT at E+0x50. That matches `OutBuffer` array: first DWORD count, then RECT at +4. Good. Then after sub_10021AC0, `push edi` at 0x9B -> esp=E-8. `lea ecx,[esp+0x50]` at 0x9C = E-8+0x50 = E+0x48? Wait that would be E+0x48, not E+0x4C. Hmm because push edi at 0x9B decreases esp. At 0x9B before push, esp=E-4 (after push eax at 0x87? No call sub_10021AC0 uses cdecl? It may clean? sub_10021AC0 is __thiscall? It takes this in ecx and lprcDst on stack. It likely does not clean stack. So after call, esp still E-4. Then push edi -> esp=E-8. lea ecx,[esp+0x50] = E+0x48. But then push ecx -> esp=E-12. mov ecx,esi; call sub_100144D0. Wait sub_100144D0 expects a1 in ecx (esi), Src on stack? It is __userpurge: a1@ecx, Src, a3, a4. At call, stack top? push ecx (Src?) then call. So Src = E+0x48? That doesn't match OutBuffer E+0x4C. Maybe sub_10021AC0 cleans? If sub_10021AC0 is __thiscall with one stack arg, callee cleans stack (ret 4). In IDA `BOOL __thiscall sub_10021AC0(const RECT *this, LPRECT lprcDst)` uses __thiscall, callee cleans. So after call, esp restored to E. Then push edi -> esp=E-4. lea ecx,[esp+0x50] = E+0x4C. Good. So OutBuffer at E+0x4C. Great.

So initial stub can fill `[esp+0x4C]`? At entry 0x83 esp=E. Need buffer = E+0x4C = esp+0x4C. But original at 0x83 first instruction lea eax,[esp+0x50] (RECT dest). If we jmp, our stub can do:
```asm
MyInitStub:
    push eax; push ecx; push edx
    lea eax, [esp+12+0x4C] ; = original E+0x4C
    push eax
    call MyComputeDirty
    add esp,4
    pop edx; pop ecx; pop eax
    ; 现在需要跳到原 0x9B，即 push edi; lea ecx,[esp+0x50]; push ecx; mov ecx,esi; call sub_100144D0
    jmp g_init_after_fill ; base+0x9B
```
But original after sub_10021AC0 at 0x9B does `push edi` (edi=0), then lea ecx,[esp+0x50]. If we jump to 0x9B, stack is original E (since we cleaned our pushes). Good. MyComputeDirty should fill count+rects at E+0x4C. For first call prev invalid -> count=1, rect full screen. Good.

Need patch at 0x83: bytes `8D 44 24 50 50` (5 bytes) replace with `jmp MyInitStub` (E9 rel32) exactly 5 bytes. No NOP needed. Stub jumps to 0x9B. Great.

For hHandle 0x369: first 7 bytes `8D 94 24 D4 0C 00 00`; replace first 5 with jmp, next 2 NOP. Stub fills buffer at E+0xCD4? At entry esp=E (original at 0x369). Buffer = E+0xCD4. Then jump to 0x388? Wait original block after 0x369:
0x369 lea edx,[esp+0xCD4]
0x370 mov edi,1
0x375 push edx
0x376 lea ecx,[esi+0x1B8]
0x37C mov [esp+0xCD4],edi
0x383 call sub_10021AC0
0x388 push 0
0x38A lea eax,[esp+0xCD4]
0x391 push eax
0x392 mov ecx,esi
0x394 call sub_100144D0
We want to skip sub_10021AC0 and set count. Our stub can fill buffer at E+0xCD4 and set edi=1, then jump to 0x388. At 0x388 `push 0` (a3?) and 0x38A lea eax,[esp+0xCD4]. At that point esp after push 0 = E-4. lea eax,[esp+0xCD4] = E+0xCD0? Wait original after `push 0` at 0x388, esp=E-4, then `lea eax,[esp+0xCD4]` = E+0xCD0. But earlier buffer was E+0xCD4. Hmm because push 0 shifts. Let's recompute original: At 0x369 esp=E. 0x369 lea edx,[esp+0xCD4]=E+0xCD4. 0x375 push edx -> esp=E-4. 0x37C mov [esp+0xCD4],edi -> address=(E-4)+0xCD4=E+0xCD0, not E+0xCD4! Wait this sets count? Maybe Src at E+0xCD0? Let's see: `Src` IDA [ebp-CD8h], `v39` [ebp-CD4h]. At 0x369, IDA code says `Src = 1; sub_10021AC0(&v39); sub_100144D0(&Src,0);` In machine, `lea edx,[esp+0xCD4]` might be &v39? Then push edx; then `mov [esp+0xCD4],edi` after push sets Src? Let's compute if at 0x369 esp corresponds to IDA ebp-0x1998? Hard. But original code works. If we jump to 0x388, we need match stack. At 0x388 original expects esp=E-4 (because edx still pushed from 0x375). But if our stub doesn't push edx, esp=E. Jumping to 0x388 would have wrong stack: `push 0` -> E-4; `lea eax,[esp+0xCD4]` -> E+0xCD0, whereas original at that point after push 0 has esp=E-8? Let's recalc original stack:
At 0x369 esp=E.
0x375 push edx -> esp=E-4.
0x383 call sub_10021AC0: __thiscall cleans stack arg, so after call esp=E-4? Wait call pushes return, callee cleans arg including return? __thiscall with stack arg: callee `ret 4` pops arg and return. So before call, esp=E-4 (arg at [esp]). Call pushes return -> esp=E-8; callee ret 4 -> esp=E-4+4? Actually ret 4 pops return and adds 4 to esp: after return, esp = E-8+4+4 = E? Let's compute: before call esp=E-4 (arg). call -> esp=E-8, [esp]=ret. callee ret 4 -> pops ret (esp=E-4), then adds 4 -> esp=E. So after sub_10021AC0, esp=E. Then 0x388 push 0 -> esp=E-4. 0x38A lea eax,[esp+0xCD4] = E-4+0xCD4 = E+0xCD0. Then push eax -> esp=E-8. 0x392 mov ecx,esi; call sub_100144D0. So Src argument = E+0xCD0? But earlier `mov [esp+0xCD4],edi` at 0x37C when esp=E-4 set address E-4+0xCD4=E+0xCD0. So Src at E+0xCD0, count=1. And sub_10021AC0 wrote RECT to E+0xCD4 (&v39). So buffer starts at E+0xCD0: count + RECT. Good. So our stub should fill buffer at E+0xCD0, not E+0xCD4. At entry esp=E, buffer = esp+0xCD0. After fill, set edi=1, jump to 0x388 with esp=E (same as original after sub_10021AC0). At 0x388 push 0 -> E-4; lea eax,[esp+0xCD4] = E+0xCD0; push eax -> Src correct. Perfect. So stub:
```asm
MyHHandleStub:
    push eax; push ecx; push edx
    lea eax, [esp+12+0xCD0]
    push eax
    call MyComputeDirty
    add esp,4
    pop edx; pop ecx; pop eax
    mov edi,1
    jmp g_hHandle_after_fill ; base+0x388
```
Patch at 0x369: 5-byte jmp + 2 NOP.

For main path first `sub_10020710` at 0x264: we can replace call with `call MyComputeDirty` (E8 rel32). But MyComputeDirty expects [esp+4] buffer. At call site, before call: `lea edx,[esp+0x58]; push edx; call sub_10020710`. So [esp+4] = buffer. Good. No stack change. Patch 5 bytes at 0x264. Second at 0x2C4 similarly.

For `sub_10014DB0` path in main at 0x26D and 0x2E1: they use same OutBuffer filled by sub_10020710. Since we replaced sub_10020710 with MyComputeDirty, buffer is filled. No need patch sub_10014DB0.

For initial branch at 0x83: patch 5 bytes to jmp MyInitStub. Stub fills buffer at E+0x4C and jumps to 0x9B. Need ensure MyComputeDirty knows buffer pointer. At entry 0x83 esp=E. Buffer = E+0x4C = esp+0x4C. Stub:
```asm
MyInitStub:
    push eax; push ecx; push edx
    lea eax, [esp+12+0x4C]
    push eax
    call MyComputeDirty
    add esp,4
    pop edx; pop ecx; pop eax
    jmp g_init_after_fill ; base+0x9B
```
At 0x9B original `push edi` (edi=0). Good. But original initial branch also sets `*(DWORD*)OutBuffer = 1` at 0x8E; we skip it; MyComputeDirty sets count. For first frame prev invalid -> count=1. Good.

Need provide MASM code with global variables and C function prototype. Also mention patch helper `Patch5` / `Patch7`.

Need discuss reusing original functions: Yes, `sub_100144D0`, `sub_10014DB0`, `sub_10013B40` and all region functions reused. We only replace dirty source `sub_10021AC0` and `sub_10020710`. `sub_10020710` might have side effects; if it does more than fill buffer, need preserve them. From code, it likely just fills UpdateRects from internal state. If it has side effects, call it first then overwrite buffer? But then still uses original dirty. Better analyze. We can mention check.

Need answer "需要更改函数的哪个部分" with offsets. We'll present table.

Need answer "能否复用部分/全部原先脏矩形相关的函数" with yes and list.

Need give concrete MASM. We'll write MASM with external C function `ComputeDirtyRects` (cdecl) that fills UpdateRects and returns count. Include C signature. Provide stubs. Provide patch code using `VirtualProtect` maybe in C or asm. Keep concise but complete.

Need be careful with `MyComputeDirty` cdecl stack. In MASM:
```asm
MyComputeDirty proc
    push ebx
    push esi
    push edi
    push ebp
    mov eax, [esp+20] ; original [esp+4]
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
Wait after 4 pushes, original [esp+4] is at [esp+4+16]=[esp+20]. Yes. But CComputeDirtyRects signature: `int CComputeDirtyRects(UpdateRects* out, BYTE* bits, BYTE* prev, int w, int h, int stride, int bpp, int* valid)`. Push order right-to-left: push valid, bpp, stride, h, w, prev, bits, out. That's 8 args = 32 bytes. Good. Returns count in eax.

Need note `CComputeDirtyRects` must update `g_prev` and `g_valid`; if dimensions change, full screen. It should also handle `GdiFlush()` before reading bits. In C function call GdiFlush.

Need mention `g_bits` is fixed pointer. Need set width/height/stride/bpp from DIB info. If `bits` is DIB Section pixel pointer, stride = ((width*bpp+31)&~31)/8.

Need mention `UpdateRects` layout: count at +0, rects at +4.

Need mention patching offsets are relative to function start; if module base changes, use base+offset. Since sub_100157C0 likely at 0x100157C0, offsets: 0x83, 0x264, 0x2C4, 0x369. Also initial branch 0x83. Need include 0x369 patch 7 bytes. Main path calls at 0x264 and 0x2C4. Maybe also 0x250? Wait first main path call to sub_10020710 at 0x264 (from bytecode: `E8 E8 AC 00 00` at 0x264). Let's verify offset: At 0x246 push 0xC80; 0x24B lea ecx; 0x24F push 0; 0x251 push ecx; 0x252 mov [esp+0x58],0; length? `C7 44 24 58 00 00 00 00` is 8 bytes: 0x252 to 0x25A. Then 0x25A `E8 B0 F8 01 00` call memset -> next 0x25F. 0x25F `8D 54 24 58` lea edx -> 0x263. 0x263 `52` push edx -> 0x264. 0x264 `E8 E8 AC 00 00` call sub_10020710 -> next 0x269. Yes. Second at 0x2C4: 0x2B6 `8B CE`; 0x2B8 `E8 A0 A3 FF FF` call sub_1000FE30; 0x2BD `8D 54 24 4C`; 0x2C1 `52`; 0x2C2 `8B F8`; 0x2C4 `E8 74 AC 00 00` call sub_10020710; next 0x2C9 `83 C4 04`. Yes.

What about 0x286 path uses sub_100144D0 with OutBuffer; filled by first MyComputeDirty. 0x2E8 path uses OutBuffer filled by second. Good.

What about 0x26D sub_10014DB0 path and 0x2E1 sub_10014DB0: same buffer.

Need mention if `sub_10020710` has side effects, call original first then overwrite buffer? But then original dirty is computed; we can ignore. However if it updates internal state needed by other functions, must call it. We can in MyComputeDirty not call original. If needed, at call site we could patch after call? Actually we replace call, so original not called. If side effects needed, better patch inside `sub_10020710` itself or call original then overwrite. We'll note.

Need provide `PatchJmp` code maybe:
```asm
; 在目标地址写入 E9 rel32
; 参数：pPatch, pTarget
Patch5 proc uses esi edi
    mov esi, [esp+8] ; pPatch
    mov edi, [esp+12] ; pTarget
    mov eax, edi
    sub eax, esi
    sub eax, 5
    mov byte ptr [esi], 0E9h
    mov [esi+1], eax
    ret
Patch5 endp
```
Need VirtualProtect before writing, FlushInstructionCache after. We can mention.

Need mention absolute jump if hook not within rel32: use `FF 25` 6-byte, but our patches at 0x83 and 0x264/0x2C4 are 5 bytes exactly; cannot use 6. So hook must be within ±2GB. If same DLL, fine. If not, allocate trampoline near module.

Need final structure:
1. 定位结果表.
2. 修改策略.
3. MASM 代码.
4. 复用说明.
5. 注意事项/缺少信息.

Let's craft final answer with enough detail but not overly huge. Desired oververbosity 5. We'll include code snippets.

Need ensure MASM syntax: `.386`, `.model flat, stdcall`, `option casemap:none`. `extern CComputeDirtyRects:PROC`. Globals `g_bits:DWORD`, etc. Use `public`? Provide as template.

For stubs, use labels `g_init_after_fill`, `g_hHandle_after_fill` as DWORD addresses. In MASM, `jmp g_init_after_fill` where g_init_after_fill is memory containing address -> need `jmp dword ptr [g_init_after_fill]` if indirect. Or define `g_init_after_fill dd 0` and use `jmp g_init_after_fill`? In MASM, `jmp g_init_after_fill` if g_init_after_fill is label address, it's direct relative. But if runtime address computed, use `jmp dword ptr [g_init_after_fill]`. We'll write `jmp dword ptr [g_init_after_fill]`.

Need be careful with `push eax` etc and `MyComputeDirty` return. In stub:
```asm
MyInitStub proc
    push eax
    push ecx
    push edx
    lea eax, [esp+12+4Ch]
    push eax
    call MyComputeDirty
    add esp, 4
    pop edx
    pop ecx
    pop eax
    jmp dword ptr [g_init_after_fill]
MyInitStub endp
```
At entry esp=E. After 3 pushes esp=E-12. `[esp+12+4Ch]` = E+4Ch. Good.

MyHHandleStub:
```asm
MyHHandleStub proc
    push eax
    push ecx
    push edx
    lea eax, [esp+12+0CD0h]
    push eax
    call MyComputeDirty
    add esp, 4
    pop edx
    pop ecx
    pop eax
    mov edi, 1
    jmp dword ptr [g_hHandle_after_fill]
MyHHandleStub endp
```
At entry esp=E. buffer E+0xCD0. Good.

MyComputeDirty: cdecl. It uses `[esp+20]` after 4 pushes? Let's write:
```asm
MyComputeDirty proc
    push ebx
    push esi
    push edi
    push ebp
    mov eax, [esp+20]      ; out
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
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret
MyComputeDirty endp
```
Yes.

Need mention if `CComputeDirtyRects` returns count and updates prev; if count==0, original code may still proceed; for main path `test eax,eax` will be false -> go to timeout/retry logic. That matches original semantics: no dirty -> no encode. For hHandle/init path, we always call sub_100144D0 even count=0; sub_10013B40 will return 0 and skip. Could optimize but not needed.

Need mention patch bytes:
- 0x83: `E9 rel32` (5 bytes), skip `8D 44 24 50 50`.
- 0x264: `E8 rel32` to MyComputeDirty (5 bytes).
- 0x2C4: same.
- 0x369: `E9 rel32` + `90 90` (7 bytes).
Also maybe 0x250? No.

Need mention `g_init_after_fill = base + 0x9B`, `g_hHandle_after_fill = base + 0x388`.

Need mention `base` is runtime address of `sub_100157C0` (e.g., module base + RVA). Offsets from function start.

Need mention `UpdateRects` size 3204, matching OutBuffer and Src buffers. For hHandle buffer starts at E+0xCD0; for initial E+0x4C. Main buffers from sub_10020710 are OutBuffer at [esp+...] already size 3204.

Need mention `GdiFlush()` inside C function before reading `bits`.

Need mention if `bits` is DIB Section, stride formula and `biHeight` sign.

Need answer "2) 能否复用部分/全部原先脏矩形相关的函数" yes: all consumers unchanged. Only replace producers `sub_10021AC0` and `sub_10020710`. `sub_10013B40` still does IntersectRect with `this+240`, region union, merge, encode. So reuse 100% of original dirty rect consumption. If `sub_10020710` has side effects, call it first then overwrite `OutBuffer`; otherwise replace.

Need mention `sub_10014DB0` path also unchanged.

Need mention `v16` (a3) still passed; if it adds extra rect, that's fine or pass 0 to rely purely on frame diff. But in main path `v16 = sub_1000FE30(a1)` is passed; if you want pure frame diff, pass 0 at call sites? But that changes original code. Since `sub_10013B40` intersects with `this+240`, extra rect from `v5` may expand region but usually inside full screen. If you want no extra, patch call to `sub_100144D0` to push 0 instead of v16? But not necessary.

Need final. Ensure Chinese. Use markdown. Keep code blocks.

Let's write final answer.

</details>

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

<details><summary>思考</summary>

用户要求：用可视化节点方式表达逻辑，每一个函数都要。

涉及的函数：
1. sub_100157C0（主线程）
2. sub_100144D0（编码/发送）
3. sub_10013B40（脏矩形处理/区域集合）
4. sub_10021AC0（获取刷新 RECT）
5. sub_10013870（通知/提交）

用户要"可视化节点方式"，我可以用 Mermaid flowchart 或者 ASCII 节点图。用 Mermaid 比较清晰，但也可以两者结合。考虑到函数复杂度，用 Mermaid flowchart 表达控制流，节点标注关键调用。

每个函数一个图，节点用形状区分：
- 圆形/椭圆：开始/结束
- 矩形：处理
- 菱形：判断
- 平行四边形：输入输出/调用

用 Mermaid 语法。

sub_100157C0 有嵌套循环和很多分支，要简化但保留关键路径。

让我逐个画。

### sub_100157C0
入口 → GetThreadDesktop → 检查 sub_1000E9A0 → 取4个句柄 → 分支 a1+656
- 656==0: OutBuffer[0]=1; sub_10021AC0(&OutBuffer[4]); sub_100144D0(OutBuffer,0)
- else: sub_10013870

然后初始化 fps 间隔、TickCount，进入 while(1) 外层循环：
- 内层 while: WaitForMultipleObjects(4, handles, 0, a1+232) → 更新帧间隔 → 若未到时间则 Sleep → 否则 break
- 检查 sub_1000E9A0
- 如果 v14==0 或 Handles 有信号 → break 退出
- 如果 v28==1 或 hHandle 有信号: ResetEvent(hHandle); 分支 656: sub_10013870 / Src=1; sub_10021AC0(&v39); sub_100144D0(&Src,0); v27=1; ++v25; TickCount
- else: 如果 v28!=3 且 hEvent 有信号 → ResetEvent(hEvent); EnterCS; sub_10012480; sub_10011F80 → 成功: LeaveCS; v29; v25=0; LABEL_28 ... 失败: LeaveCS; OutputDebugString
  - 否则 goto LABEL_28

LABEL_28:
- 如果 v28==258 且 a1+436: sub_100208E0
- else: v16=sub_1000FE30; memset(OutBuffer); sub_10020710(OutBuffer) → 成功: 分支656: sub_10014DB0 / sub_100144D0; v27=1; ++v25
  - 失败: 如果 v27 或超时: goto LABEL_46
  - 否则 v18=sub_1000FE30; sub_10020710 → 分支调 sub_10014DB0/sub_100144D0; sub_1000FFE0; v27=0; ++v25
  - LABEL_46: 如果 v28==2 或 v32 有信号: ResetEvent(v32)

退出循环：
- 如果 656==0: rc={0,0,1,1}; sub_10011990(&rc)
- 计算 fps，输出
- sub_1002FDC0
- return sub_1000EAB0(hObj)

### sub_100144D0
入口 → 如果 a1+264 >= 100: return sub_100141B0(Src,a3)
→ v37 = sub_10012EF0(&v36)
→ 如果 sub_10013B40(Src,a3,0,&v36) 成功:
  - v6=sub_10021A10(a1+484); memcpy(a1+216, a1+484, v6)
  - 如果 (sub_1000ECA0(a1+440)-4) <= 3:
    - 设置 BITMAPINFOHEADER：biBitCount=24, biCompression=0
    - v8=a1+220; *(v8+28)=24; CopyRect(v8+12, a1+240)
    - 遍历 v37 链表节点 v9:
      - xLeft = {v9[2], v9[3], v9[4], v9[5]}
      - sub_10021990(&xLeft,&xLeft); sub_10010670(&xLeft); sub_100107E0(&xLeft)
      - v13=0; 循环 while v13 < bottom-top:
        - sub_100214C0 取行数据
        - memcpy(a1+220+52, a1+216, 0x28)
        - EncodeToJPEGBuffer
        - 虚函数发送
        - SetRect(v8+32, ...)
        - sub_1000FF90 发送
        - v13 += Src
      - 下一节点
→ return sub_10012F10(v28)

### sub_10013B40
入口 → 如果 *(DWORD*)Src == 0: goto LABEL_37
→ 如果 !sub_1000FF30(&rc1,&a3): return 0
→ 如果 !EqualRect(&rc1, v7+240) 或 a3 != v7+256:
  - sub_100210B0; sub_100229A0; CopyRect(v7+240,&rc1); v7+256=a3
  - 如果 a3 <= 8: return 0
  - 如果 left: sub_10022D20(v7+440, v7+240); EnterCS(v7+324); sub_10012480; sub_10011F80 → 失败: 输出+LeaveCS+return 0
  - else: memcpy(a1+216, a1+484, sub_10021A10)
  - goto LABEL_12
→ LABEL_12:
  - sub_10023E70(v7+620)
  - 如果 *(DWORD*)Src:
    - 遍历 rects: IntersectRect(&rcDst, v7+240, rect); sub_10024010(&rcDst)
  - 如果 !left && v5 && (v5[0]&3) && (v5[16]&7):
    - 计算 rcSrc2; IntersectRect(&rcDst, v7+240, &rcSrc2); sub_10024010(&rcDst)
  - sub_10023F70(&rc)
  - 如果 sub_100219E0(&rc) >= 0x2000: sub_10024170(a5); v16=a5
  - else: v17=a5[1]; v18=*v17; Srcd=sub_10012FB0(*v17,*v17+4,&rc); sub_10012D20(1); *(*v17+4)=Srcd; *Srcd[1]=Srcd
  - sub_10022260(v7+440); sub_10021A40(v7+440); GdiFlush()
  - 遍历 a5 链表节点 i:
    - rcSrc = {i[2],i[3],i[4],i[5]}
    - sub_10022D20(v7+440, &rcSrc)
  - GdiFlush(); v6=1
→ LABEL_37:
  - 如果 v5 && (v5[0]&3) && (v5[16]&7):
    - 计算 stride/size
    - 如果 (v5[0]&2): 分配/扩展 v45+640; 填头; 分支 alpha
    - sub_10023A60(v34)
    - LABEL_63:
      - sub_10023C60(v5+4, v5+8)
      - v45+648=v5+4; v45+652=v5+8
      - EnterCS(v45+324)
      - rcSrc.left=1129664595; rcSrc.top=16; rcSrc.right=GetTickCount(); rcSrc.bottom=v5+4 | v5+8<<16
      - sub_1000FF90(&rcSrc, 16, 0)
      - LeaveCS
      - return 1
  - 如果 v6 && v5: 如果 v7+648 != -1 && v7+652 != -1: sub_10023C60(...)
  - return v6

### sub_10021AC0
```
BOOL sub_10021AC0(const RECT *this, LPRECT lprcDst) {
    return CopyRect(lprcDst, this + 3);
}
```
极简：CopyRect(lprcDst, this+0x30)

### sub_10013870
入口 → 如果 *(this+660):
  - EnterCS(this+140)
  - v2 = sub_10013290(0x10, v6)
  - 如果 v2: 初始化节点; sub_100133F0(v2, v5); SetEvent(*(this+168))
  - LeaveCS
- else:
  - v3=*(this+672); 如果 v3: v4=*(this+676); 如果 v4: sub_1000FF90(v3,v4,1)
  - 如果 *(this+664): 调用虚函数+16

用 Mermaid 画。因为用户说"每一个函数都要"，我给5个 Mermaid 图。

Mermaid flowchart 语法：
```mermaid
flowchart TD
    A([开始]) --> B[处理]
    B --> C{判断}
    C -->|是| D[...]
    C -->|否| E[...]
```

注意中文和特殊字符在 Mermaid 里要注意转义。用引号包裹标签。

让我写。注意不要太长导致渲染问题，但要保留关键逻辑。

我会给每个函数一个 Mermaid flowchart TD，节点用简短中文描述，标注关键 API。

开始写。

</details>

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

<details><summary>思考</summary>

用户问的是每个函数负责什么，哪些是“汇聚的”。“汇聚”应该指多个调用路径/多个来源汇总到一起的节点。我需要逐个函数说明职责，然后指出汇聚点（数据流/控制流汇合的地方）。

基于前面的分析，逐个函数：

1. sub_100157C0：主线程调度器/事件循环。职责是等待事件、决定何时采集/编码、统计帧率。它是“控制流汇聚点”——多个等待句柄（Handles、hHandle、hEvent、v32、超时）都会汇聚到同一循环体。

2. sub_100144D0：编码/发送执行函数。职责是把脏矩形缓冲区变成 JPEG/H264 编码帧并发送。它是“数据汇聚点”——所有脏矩形来源（初始化、hHandle事件、超时数据、帧差结果）最终都汇聚到这里。

3. sub_10013B40：脏矩形→区域集合→编码入口。职责是校验格式、把脏矩形列表求交并入区域集合（v7+620）、取边界、转链表、对每块调 sub_10022D20、把 v5 数据打包发送。它是“矩形汇聚点”——Src 的 RECT 数组和 v5 算出的矩形都汇聚到同一个区域集合 v7+620。

4. sub_10021AC0：单矩形刷新源。只 CopyRect this+3。是“数据源”，不是汇聚点。

5. sub_10013870：事件通知/提交旁路。职责是向事件队列插入节点并 SetEvent，或直接提交。是“分支旁路”，不是汇聚点。

汇聚点：
- 控制流汇聚：sub_100157C0 的 while 循环体（所有事件都回到 WaitForMultipleObjects 之后统一处理）
- 数据流汇聚：sub_100144D0 的入口（所有脏矩形来源）
- 区域汇聚：sub_10013B40 的 v7+620 区域集合（Src 数组 + v5 矩形）
- 编码汇聚：sub_1000FF90（sub_10013B40 末尾和 sub_10013870 都调用它）

需要区分“汇聚”可能是说多个调用者汇聚到一个函数（fan-in），也可能是一个函数内多个来源汇聚到一个变量。两者都讲。

让我组织答案：先逐个函数讲职责+输入输出+调用者，然后单列“汇聚点”章节，分控制流汇聚、数据流汇聚、区域汇聚、编码汇聚四类，用表格和 mermaid 表达。

保持可视化节点风格，用表格+mermaid。

注意用户是中文提问，回答中文。

对于调用关系，sub_100144D0 被 sub_100157C0 调（多处），也可能被别处调（未知）。sub_10013B40 被 sub_100144D0 调。sub_10021AC0 被 sub_100157C0 调两处。sub_10013870 被 sub_100157C0 调。sub_1000FF90 被 sub_10013B40 和 sub_10013870 调。

还要提到 sub_100144D0 开头 if a1+264>=100 转 sub_100141B0，这是分流不是汇聚。

结构：
- 一、逐函数职责表
- 二、调用/数据流图
- 三、汇聚点分析（4类）
- 四、对替换脏矩形的意义

Mermaid 图要清晰。用 flowchart TD 或 LR。

细节：
sub_100157C0 汇聚：WaitForMultipleObjects 返回后，v28 判断 hHandle/hEvent/v32/超时，但都回到同一个大循环，且所有分支最终都调用 sub_100144D0 或 sub_10013870 或继续循环。它是“调度汇聚”。

sub_100144D0 汇聚：调用点至少 4 处（初始化、hHandle、超时成功、超时重试），全部汇聚到同一个函数入口，然后统一走 sub_10013B40。

sub_10013B40 汇聚：Src+4 的 RECT 数组循环 + v5 的 rcSrc2 → sub_10024010 并入 v7+620。这是“区域汇聚”。

sub_1000FF90 汇聚：sub_10013B40 末尾和 sub_10013870 都调用它，是“提交汇聚”。

sub_10012F10 / sub_10012EF0 是链表生命周期，不是汇聚。

sub_10021AC0 不汇聚，是源。

sub_10013870 是分支，不汇聚（除了 SetEvent 那个事件对象 this+168，可能被别处等待）。

好，写答案。

</details>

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

<details><summary>思考</summary>

用户要求：对每一个汇聚、每一个源，描述其特点；并按上游在前、下游在后的顺序排序。

需要基于前面分析的五函数（sub_100157C0、sub_100144D0、sub_10013B40、sub_10021AC0、sub_10013870），把“源”和“汇聚”分层次，按数据流方向（上游→下游）排序。

数据流大致：
- 上游源：sub_10021AC0（单矩形刷新源）、sub_10020710（多矩形脏区源）、sub_1000FE30（数据/格式源）、v5 参数（rcSrc2 源）
- 中游汇聚：sub_100144D0 入口（数据流汇聚）
- 中游区域汇聚：sub_10013B40 的 v7+620
- 下游提交汇聚：sub_1000FF90
- 控制流汇聚：sub_100157C0 主循环（其实控制流是调度层，可以放最上游或单独说）
- 旁路：sub_10013870

用户要求“每一个汇聚，每一个源有什么特点”，按上游在前下游在后排序。

我需要组织一个清晰的列表/表格，逐个说明：
1. 源：位置、产生什么、格式、特点（固定/动态、单/多、是否经过求交、是否可替换、调用频率、线程上下文）
2. 汇聚：位置、汇入什么、输出什么、特点（格式统一、是否求并集、是否可复用、锁/临界区、是否旁路）

排序：先源（上游），再汇聚（下游）。源之间也按上游到下游：sub_10021AC0 / sub_10020710 / sub_1000FE30 / v5 参数 其实是在 sub_100157C0 或 sub_100144D0 上游。然后 sub_100144D0 入口汇聚，再 sub_10013B40 v7+620 区域汇聚，再 sub_1000FF90 提交汇聚。控制流汇聚 sub_100157C0 可以放最前面作为调度汇聚，或者放最后说明。旁路 sub_10013870 单独。

我认为可以这样组织：

一、源（上游→下游）
1. sub_100157C0 主循环的等待分派（控制流源/汇聚？它其实是调度，不是脏矩形源。但用户说“每一个汇聚，每一个源”，控制流汇聚也算汇聚。可以把它作为“控制流汇聚”放在最上游，因为它是所有事件的入口）
实际上控制流汇聚是调度层，数据流从它下面产生。我把它列为“调度层汇聚”放在最前，然后源，然后数据汇聚，然后区域汇聚，然后提交汇聚。

但用户说“按上游在前，下游在后排序”，那控制流汇聚在最上游，应该排最前。

排序方案：

**A. 调度层（最上游）**
- 汇聚：sub_100157C0 主循环的 WaitForMultipleObjects 分派

**B. 脏矩形/数据源（上游）**
- 源1：sub_10021AC0（单矩形刷新源）
- 源2：sub_10020710（多矩形脏区源）
- 源3：sub_1000FE30（数据/格式源，v16/v5）
- 源4：v5 参数 rcSrc2（格式矩形源）

**C. 数据流汇聚（中游）**
- 汇聚：sub_100144D0 入口

**D. 区域汇聚（中下游）**
- 汇聚：sub_10013B40 的 v7+620 区域集合

**E. 提交汇聚（下游）**
- 汇聚：sub_1000FF90

**F. 旁路（独立）**
- sub_10013870

每个要写特点。特点包括：
- 产生什么（数量、格式）
- 固定/动态
- 是否求交/裁剪
- 调用频率/时机
- 线程/锁
- 可替换性
- 与下游的关系

让我详细写。

注意：sub_10020710 在 sub_100157C0 中调用两次（0x264, 0x2C4），输出到 OutBuffer。它产生 count + RECT[] 格式（推断，因为 OutBuffer 直接传给 sub_100144D0）。特点：多矩形、动态、由内部状态决定、调用频率高（每帧超时分支）、可能还有副作用。

sub_10021AC0：单矩形、固定 this+3、CopyRect 无计算、调用在初始化分支和 hHandle 分支、频率低（初始化/事件触发）。

sub_1000FE30：返回 v16，作为 v5 传给 sub_100144D0。v16 可能携带编码格式/帧类型/尺寸信息。特点：不是矩形源，是格式/数据源；影响 sub_10013B40 的格式判断和 v5 分支。

v5 参数 rcSrc2：在 sub_10013B40 内部，从 v5+4/8/20/24/32/36 算出 rcSrc2，IntersectRect 后并入。特点：单个矩形、条件触发（!left && v5 && v5[0]&3 && v5[16]&7）、依赖 v5 格式、与 Src 矩形求并集。

sub_100144D0 入口：4 个调用点汇合，统一 count+RECT[] 格式，第二个参数 v5 可能非 0，内部调 sub_10013B40。特点：数据流汇聚、格式统一、有 a1+264>=100 的短路、有 a1+656 分支（外部决定走 sub_10014DB0 还是 sub_100144D0，但入口都是这个函数）。

sub_10013B40 v7+620：区域集合，Src 数组 + v5 矩形汇入，sub_10024010 并集，sub_10023F70 取边界，sub_100219E0 面积判断，sub_10024170/sub_10012FB0 转链表。特点：区域汇聚、求并集、裁剪到 v7+240、有面积阈值 0x2000、输出 a5 链表、GdiFlush 同步。

sub_1000FF90：提交汇聚，sub_10013B40 末尾和 sub_10013870 非事件分支都调用。特点：提交汇聚、参数不同（一个传 rcSrc 头+16，一个传 v3,v4,1）、线程/锁（sub_10013B40 在 CS v45+324 内调用）。

sub_10013870：旁路，a1+656!=0 时走事件队列，SetEvent(this+168)，或直接 sub_1000FF90/虚函数。特点：旁路、不经过 sub_100144D0、事件队列插入、有临界区 this+140。

sub_100157C0 主循环：控制流汇聚，4 个等待句柄+超时汇合到 v28，分派到 hHandle/hEvent/超时/退出。特点：控制流汇聚、调度层、决定何时调用源和汇聚、帧率统计、a1+656 分支决定走 sub_100144D0 还是 sub_10013870。

我按上游→下游排列：

1. sub_100157C0 主循环分派（控制流汇聚，最上游调度）
2. sub_10021AC0（源，单矩形）
3. sub_10020710（源，多矩形）
4. sub_1000FE30（源，数据/格式）
5. v5 rcSrc2（源，格式矩形，在 sub_10013B40 内）
6. sub_100144D0 入口（数据流汇聚）
7. sub_10013B40 v7+620（区域汇聚）
8. sub_1000FF90（提交汇聚）
9. sub_10013870（旁路，与主链并行，可放最后或单独）

但 v5 rcSrc2 在 sub_10013B40 内部，比 sub_100144D0 入口下游，比 v7+620 汇聚上游。所以顺序：sub_100144D0 入口 → v5 rcSrc2 → v7+620 汇聚。

sub_10013870 旁路与主链并行，可以放在最后作为“独立旁路”，或者放在提交汇聚旁边。按上游下游，它从 sub_100157C0 分派出来，汇入 sub_1000FF90（部分）或 SetEvent。可以放在 sub_1000FF90 之前或之后说明。我把它作为“旁路汇聚/源”单独一节，放在主链之后。

用户说“每一个汇聚，每一个源”，所以旁路里的 SetEvent 也可以算一个汇聚/源。我把它列出来。

最终结构：

**一、调度层汇聚（最上游）**
- 汇聚A：sub_100157C0 主循环 WaitForMultipleObjects 分派

**二、源（上游，按产生顺序）**
- 源1：sub_10021AC0
- 源2：sub_10020710
- 源3：sub_1000FE30
- 源4：v5 rcSrc2（sub_10013B40 内）

**三、数据流汇聚（中游）**
- 汇聚B：sub_100144D0 入口

**四、区域汇聚（中下游）**
- 汇聚C：sub_10013B40 v7+620

**五、提交汇聚（下游）**
- 汇聚D：sub_1000FF90

**六、旁路（独立）**
- 汇聚E：sub_10013870 的 SetEvent(this+168)

每个写特点，用表格或分点。要简洁但完整。

特点维度：
- 位置/触发条件
- 产出格式/数量
- 固定/动态
- 是否求交/合并
- 调用频率
- 线程/锁
- 可替换性/复用性
- 与上下游关系

开始写。

</details>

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

<details><summary>思考</summary>

用户问的是“每一个源都是什么条件才调用的”。这里的“源”指的是前面总结的源层：sub_10021AC0、sub_10020710、sub_1000FE30、v5 rcSrc2，以及旁路 sub_10013870。需要回到 sub_100157C0 和 sub_10013B40 的代码，精确说明每个源被调用的条件。

让我重新仔细阅读代码，梳理调用条件。

### sub_100157C0 中的调用点

1. **初始化分支**（函数开头）：
```c
v9 = *(_DWORD *)(a1 + 656) == 0;
...
if ( v9 )  // 即 a1+656 == 0
{
    *(_DWORD *)OutBuffer = 1;
    sub_10021AC0((LPRECT)&OutBuffer[4]);
    sub_100144D0(OutBuffer, 0);
}
else
{
    sub_10013870(a3, a2);
}
```
条件：`a1+656 == 0` 时调用 `sub_10021AC0` 和 `sub_100144D0`；否则调用 `sub_10013870`。这是**函数入口处，无条件执行一次**（当然前提是 sub_1000E9A0/sub_1000EBE0 通过）。

2. **主循环内 hHandle 分支**：
```c
if ( v28 == 1 || !WaitForSingleObject(hHandle, 0) )
{
    ResetEvent(hHandle);
    if ( *(_DWORD *)(a1 + 656) )
    {
        sub_10013870(v21, v23);
    }
    else
    {
        Src = 1;
        sub_10021AC0(&v39);
        sub_100144D0(&Src, 0);
    }
    ...
}
```
条件：`WaitForMultipleObjects` 返回 `v28 == 1`，**或** `WaitForSingleObject(hHandle, 0)` 返回 0（即 hHandle 有信号）。然后 `a1+656 == 0` 时调用 `sub_10021AC0` + `sub_100144D0`；否则调用 `sub_10013870`。

3. **主循环 hEvent 分支 / LABEL_28**：
```c
else
{
    if ( v28 != 3 && WaitForSingleObject(hEvent, 0) )
        goto LABEL_28;
    ResetEvent(hEvent);
    ...
}
```
这是 hEvent 分支，不是脏矩形源，而是 InitH264。需要注意 `v28 != 3 && WaitForSingleObject(hEvent, 0)` 为真时跳到 LABEL_28。如果 hEvent 有信号（WaitForSingleObject 返回 0），则进入 ResetEvent 并初始化 H264，成功后落到 LABEL_28。如果 `v28 == 3`，也跳过 WaitForSingleObject 直接进 ResetEvent。

4. **LABEL_28 分支**：
```c
LABEL_28:
    if ( v28 == 258 && *(_DWORD *)(a1 + 436) )
    {
        sub_100208E0();
    }
    else
    {
        v16 = (void *)sub_1000FE30(a1);
        if ( v16 ) { v27 = 1; TickCount = GetTickCount(); }
        memset(OutBuffer, 0, sizeof(OutBuffer));
        if ( sub_10020710(OutBuffer) )
        {
            if ( *(_DWORD *)(a1 + 656) )
                sub_10014DB0((LPCRITICAL_SECTION)OutBuffer, v16);
            else
                sub_100144D0(OutBuffer, v16);
            ...
        }
        else
        {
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
            v17 = GetTickCount();
            ++v25;
        }
        TickCount = v17;
    LABEL_46:
        if ( v28 == 2 || !WaitForSingleObject(v32, 0) )
            ResetEvent(v32);
    }
```

什么时候到 LABEL_28？两种路径：
- hEvent 有信号且 InitH264 成功（或 v28==3 时跳过检查直接成功？需要仔细看）
- 或者 `if ( v28 != 3 && WaitForSingleObject(hEvent, 0) )` 为真，直接 goto LABEL_28。

让我重新解读这个分支：

```c
else // 不是 hHandle 分支
{
    if ( v28 != 3 && WaitForSingleObject(hEvent, 0) )
        goto LABEL_28;
    ResetEvent(hEvent);
    EnterCriticalSection(a1 + 324);
    sub_10012480(v21, v23);
    v20 = a1 + 324;
    if ( sub_10011F80(v22, v24) )
    {
        LeaveCriticalSection(v20);
        v29 = GetTickCount();
        v25 = 0;
LABEL_28:
        // ... 脏矩形处理
    }
    else
    {
        LeaveCriticalSection(v20);
        OutputDebugStringW(L"InitialThreadProc InitH264 Failed!\n");
    }
}
```

所以到 LABEL_28 有两条路：
1. `v28 != 3` 且 `hEvent` 有信号（WaitForSingleObject(hEvent,0)==0），则直接 goto LABEL_28，跳过 ResetEvent 和 InitH264。
2. `v28 == 3` 或 `hEvent` 无信号，进入 ResetEvent + InitH264；若 InitH264 成功，落到 LABEL_28。

然后 LABEL_28 里：
- 如果 `v28 == 258` 且 `a1+436 != 0`，调用 `sub_100208E0()`，**不调用** `sub_10020710`。
- 否则（`v28 != 258` 或 `a1+436 == 0`）：
  - `v16 = sub_1000FE30(a1)`
  - `memset(OutBuffer, 0, sizeof(OutBuffer))`
  - 如果 `sub_10020710(OutBuffer)` 返回真：
    - `a1+656` 非零 → `sub_10014DB0(OutBuffer, v16)`
    - 否则 → `sub_100144D0(OutBuffer, v16)`
  - 如果 `sub_10020710` 返回假：
    - 如果 `v27` 非零 或 `GetTickCount() - TickCount <= a1+232`，跳到 LABEL_46（不重试）
    - 否则（`v27==0` 且 超时超过 `a1+232`）：
      - `v18 = sub_1000FE30(a1)`
      - 如果 `sub_10020710(OutBuffer)` 返回真：
        - `a1+656` 非零 → `sub_10014DB0(OutBuffer, v18)`
        - 否则 → `sub_100144D0(OutBuffer, v18)`
      - `sub_1000FFE0(a1)`
      - `v27 = 0`
  - LABEL_46：`if (v28 == 2 || !WaitForSingleObject(v32, 0)) ResetEvent(v32);`

所以 `sub_10020710` 的调用条件：
- 位于 LABEL_28 分支内；
- 排除 `v28 == 258 && a1+436 != 0`（即超时且 a1+436 非零时走 sub_100208E0，不取脏矩形）；
- 其余情况都调用 `sub_10020710(OutBuffer)`；
- 若第一次失败且 `v27==0` 且超时超过 `a1+232`，再调用一次 `sub_10020710(OutBuffer)` 重试。

`sub_1000FE30` 的调用条件：
- 第一次：在 LABEL_28 的 else 分支开头，调用一次得到 `v16`。
- 第二次：在 `sub_10020710` 第一次失败且允许重试时，调用一次得到 `v18`。
- 注意 `sub_1000FE30` 在 `sub_10020710` 之前调用。

现在看 `sub_10013B40` 中的 `v5 rcSrc2` 源：

```c
if ( !left && v5 && (*(_BYTE *)v5 & 3) != 0 && (*(_BYTE *)(v5 + 16) & 7) != 0 )
{
    ... 计算 rcSrc2 ...
    IntersectRect(&rcDst, (const RECT *)(v7 + 240), &rcSrc2);
    sub_10024010(&rcDst);
}
```

条件：
- `left == 0`（`sub_10013B40` 的第三个参数，`sub_100144D0` 调用时传的是 `0`，所以通常为真）
- `v5 != 0`（即 `sub_100144D0` 的 `a3` 参数，也就是 `sub_100157C0` 传的 `v16`/`v18` 或 `0`）
- `(*(BYTE*)v5 & 3) != 0`，即 v5 第一个 DWORD 的低 2 位非零
- `(*(BYTE*)(v5+16) & 7) != 0`，即 v5+16 处字节的低 3 位非零

这三个条件同时满足才进入。

而 `Src` 的 RECT 数组源（在 `sub_10013B40` 中）：
```c
if ( *(_DWORD *)Src )
{
    v12 = (const RECT *)(Src + 4);
    do { ... } while ( v11 < *(_DWORD *)Src );
}
```
条件：`*(DWORD*)Src != 0`，即 `UpdateRects.count > 0`。这个源不是“源函数”，而是 `Src` 参数本身携带的矩形列表。

还要注意 `sub_10013B40` 开头的提前返回：
```c
if ( !*(_DWORD *)Src )
    goto LABEL_37;
```
即 `Src->count == 0` 时直接跳过脏矩形处理（不进入区域汇聚），但仍然会到 LABEL_37 处理 `v5` 的编码数据。

还有 `sub_10013B40` 开头的 `sub_1000FF30(&rc1, &a3)`，以及格式变化检查：
```c
if ( !EqualRect(&rc1, (const RECT *)(v7 + 240)) || a3 != *(_DWORD *)(v7 + 256) )
```
这里 `a3` 是 `sub_10013B40` 的参数，也就是 `sub_100144D0` 的 `a3` 参数（v5 相关？需要澄清参数映射）。

等等，让我重新梳理 `sub_10013B40` 的参数。函数签名：
```c
int __thiscall sub_10013B40(int this, char *Src, int a3, char *left, LONG *a5)
```
而 `sub_100144D0` 里调用：
```c
if ( sub_10013B40(Src, (void *)a3, 0, (int)&v36) )
```
注意 `sub_10013B40` 是 `__thiscall`，`this` 是隐藏参数（ECX），所以实际参数是：
- `this` = ECX（可能是 `sub_100144D0` 的 `a1`？需要看汇编，但反编译代码里 `sub_100144D0` 的 `a1` 是 ECX，`Src` 是第一个显式参数，`a3` 是第二个，`a4` 是第三个。调用 `sub_10013B40(Src, a3, 0, &v36)` 时，`this` 可能是 `sub_100144D0` 的 `a1`（即 ECX 传递），`Src` 是第一个显式参数，`a3` 是第二个，`0` 是第三个（`left`），`&v36` 是第四个（`a5`）。反编译代码写的是 `sub_10013B40(Src, (void *)a3, 0, (int)&v36)`，少了 `this`，因为 `this` 是隐含的。

所以在 `sub_10013B40` 中：
- `this` = 对象指针（`sub_100144D0` 的 `a1`）
- `Src` = `sub_100144D0` 的 `Src`
- `a3` = `sub_100144D0` 的 `a3`
- `left` = 0
- `a5` = `&v36`

而 `sub_10013B40` 中 `v5 = a3`（`v5 = a3;` 在开头）。所以 `v5` 就是 `sub_100144D0` 的 `a3`，也就是 `sub_100157C0` 传给 `sub_100144D0` 的 `v16` 或 `v18`（或初始化/ hHandle 分支的 `0`）。

所以 `v5` 的条件分支对应 `sub_100144D0` 的 `a3`（即 `v16`/`v18`）非零且标志位满足。

另外 `sub_10013B40` 中 `v5` 在开头有：
```c
v5 = a3;
...
if ( !*(_DWORD *)Src )
    goto LABEL_37;
```
所以 `Src->count == 0` 时跳过区域汇聚，直接到 LABEL_37 处理 `v5` 数据。

现在整理所有源的调用条件：

**源 1：sub_10021AC0**
- 调用点 A：`sub_100157C0` 函数入口，条件 `a1+656 == 0`（且 `sub_1000E9A0`/`sub_1000EBE0` 检查通过）。
- 调用点 B：主循环 `hHandle` 分支，条件 `(v28 == 1 || WaitForSingleObject(hHandle,0)==0)` 且 `a1+656 == 0`。
- 注意：`a1+656 != 0` 时，对应调用的是 `sub_10013870`。

**源 2：sub_10020710**
- 调用点 A：LABEL_28 内，条件 `!(v28 == 258 && a1+436 != 0)`（即不是超时且 a1+436 非零），且 `Src` 相关？实际上无条件调用 `memset` 后调用 `sub_10020710(OutBuffer)`。
- 调用点 B：LABEL_28 内，第一次 `sub_10020710` 返回假，且 `v27 == 0` 且 `GetTickCount() - TickCount > a1+232`（即超时超过等待时间），再调用一次。
- 进入 LABEL_28 的条件：主循环 `else` 分支（不是 hHandle 分支），且满足以下之一：
  - `v28 != 3 && WaitForSingleObject(hEvent,0) != 0`（即不是 v28==3 且 hEvent 无信号）→ goto LABEL_28
  - `v28 == 3` 或 hEvent 有信号 → 执行 ResetEvent + InitH264，成功则到 LABEL_28
- 排除 `v28 == 258 && a1+436 != 0`。

**源 3：sub_1000FE30**
- 调用点 A：LABEL_28 的 else 分支开头（排除 `v28==258 && a1+436!=0`），在 `sub_10020710` 之前调用。
- 调用点 B：第一次 `sub_10020710` 失败且允许重试时，在第二次 `sub_10020710` 之前调用。
- 条件与 `sub_10020710` 的调用点相同，只是先于它调用。

**源 4：v5 rcSrc2**
- 位于 `sub_10013B40` 内，条件：
  - `Src->count != 0`（否则 goto LABEL_37 跳过）
  - `left == 0`（`sub_100144D0` 调用时传 0，所以通常满足）
  - `v5 != 0`（`sub_100144D0` 的 `a3`，即 `sub_100157C0` 传的 `v16`/`v18` 非零）
  - `(*(BYTE*)v5 & 3) != 0`
  - `(*(BYTE*)(v5+16) & 7) != 0`
- 注意 `v5` 在 `sub_100144D0` 初始化/hHandle 分支传 0，所以这些分支不会触发 v5 rcSrc2；只有超时分支传 `v16`/`v18` 时才可能触发。

**旁路：sub_10013870**
- 调用点 A：`sub_100157C0` 入口，条件 `a1+656 != 0`。
- 调用点 B：主循环 hHandle 分支，条件 `(v28==1 || hHandle 有信号)` 且 `a1+656 != 0`。

还需要注意 `Src` 本身作为源（`Src+4` 的 RECT 数组）的调用条件：在 `sub_10013B40` 中，`Src->count != 0` 时才遍历。`Src` 由 `sub_100144D0` 的调用点传入，因此条件与 `sub_100144D0` 的调用条件一致，并额外要求 `Src->count != 0`。

现在回答用户问题，需要逐个源说明调用条件，并且可以指出这些条件在代码中的位置和逻辑关系。

我还需要确认 `sub_1000FE30` 的返回值 `v16` 是否可能为 0，以及 `sub_10020710` 返回值的判断。从代码看：
```c
v16 = (void *)sub_1000FE30(a1);
if ( v16 ) { v27 = 1; TickCount = GetTickCount(); }
```
即使 `v16 == 0`，仍会 `memset` 并调用 `sub_10020710`，所以 `sub_1000FE30` 为 0 不影响 `sub_10020710` 被调用。但 `v5 == 0` 会让 `sub_10013B40` 的 v5 分支不触发。

另外 LABEL_28 的条件 `v28 == 258 && a1+436`：`v28` 是 `WaitForMultipleObjects` 的返回值，258 是 `WAIT_TIMEOUT`。所以超时且 a1+436 非零时，调用 `sub_100208E0`，不取脏矩形。a1+436 可能是某种“空闲/暂停”标志。

关于 `v27`：初始为 0，在 hHandle 分支、`v16` 非零、`sub_10020710` 成功等地方置 1。重试条件 `if ( v27 || GetTickCount() - TickCount <= a1+232 ) goto LABEL_46;` 即 `v27 != 0` 或 未超过等待时间 时不重试。所以重试只在 `v27 == 0` 且 超时超过 `a1+232` 时发生。

还要注意 `sub_10020710` 在 `sub_10013B40` 中并没有被调用，它是 `sub_100157C0` 的脏矩形源。而 `sub_10013B40` 的源是 `Src` 和 `v5`。

整理成表格或分段回答。用户可能希望简洁明了。需要按源逐个列出调用条件，并指出上游触发条件。可以按数据流顺序：sub_10021AC0 → sub_10020710 → sub_1000FE30 → v5 rcSrc2 → sub_10013870（旁路）。但 sub_1000FE30 在 sub_10020710 之前调用，所以顺序可以是：sub_10021AC0、sub_1000FE30、sub_10020710、v5 rcSrc2、sub_10013870。

不过 sub_1000FE30 和 sub_10020710 是同一分支，可以合并说明。为了清晰，逐个源列出。

最终回答格式：每个源一个小节，包含调用点、调用条件、上游触发条件、备注。然后一个总结表。

</details>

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

<details><summary>思考</summary>

用户提供了 `sub_10020710` 的实现，之前分析中把它当作“多矩形脏区源”。现在需要重新评估它在汇聚/源分类中的位置，以及它对之前帧差方案的影响。

`sub_10020710` 的逻辑：

```c
BOOL __cdecl sub_10020710(LPVOID lpOutBuffer)
{
  BOOL result;
  DWORD BytesReturned;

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
```

关键点：
- `0xC84 = 3204 = sizeof(UpdateRects)`。这确认了 `OutBuffer` 就是 `UpdateRects` 格式。
- 它有三个来源：
  1. `dword_10048580 != 0 && dword_10048584 != 0 && lpBaseAddress != 0`：直接从共享内存/全局地址 `lpBaseAddress` 拷贝 0xC84 字节。这是**共享内存直读**。
  2. `dword_10048580 != 0 && dword_10048584 == 0 && dword_1004859C != 0 && dword_1004859C(0, lpOutBuffer)`：调用回调函数 `dword_1004859C` 填充。这是**回调注入**。
  3. `dword_10048580 == 0`：`DeviceIoControl(hDevice, 0x222000, ...)` 从驱动读 0xC84 字节。这是**驱动 IOCTL**。

所以 `sub_10020710` 是一个**统一脏矩形读取入口**，从三种后端之一取 `UpdateRects`。这意味着：
- 之前把它当“多矩形脏区源”是对的，但它更准确是**多后端汇聚读取器**。
- 对帧差方案：可以直接把 `sub_10020710` 的调用替换为 `MyComputeDirty`，或者更巧妙——利用它的后端机制。

用户可能想知道：
1. 这个函数在源/汇聚分类中的准确位置。
2. 它如何影响帧差替换方案。
3. 三个分支分别意味着什么，是否可以利用。

需要结合之前的分析，重新定位。

`sub_10020710` 本身是“源 2”的实现，但它内部有三个汇聚分支。所以它既是源（对 `sub_100157C0` 而言），又是汇聚（对三种后端而言）。

对帧差方案：
- 最直接：在 `sub_100157C0` 的调用点把 `call sub_10020710` 改成 `call MyComputeDirty`，完全绕过它。
- 替代方案：如果 `dword_10048580 != 0` 且 `dword_10048584 == 0`，可以 hook `dword_1004859C` 回调，在回调里用帧差结果覆盖 `lpOutBuffer`。但这只覆盖回调分支。
- 共享内存分支（`lpBaseAddress`）：如果该共享内存就是脏矩形数据，说明有外部生产者，无法直接替换，除非改 `lpBaseAddress` 的内容。
- IOCTL 分支：需要改驱动或 hook `DeviceIoControl`。

关键发现：`lpBaseAddress` 和 `dword_1004859C` 是全局变量，可写。这意味着**可以用代码方式切换后端**：
- 若想让 `sub_10020710` 返回帧差结果，可以：
  - 设置 `dword_10048580 = 1`，`dword_10048584 = 0`，`dword_1004859C = MyFillRects`，让回调填充帧差结果。
  - 或者设置 `dword_10048580 = 1`，`dword_10048584 = 1`，`lpBaseAddress = &g_myUpdateRects`，让共享内存直读返回帧差结果。但这需要 `g_myUpdateRects` 始终是最新帧差结果，且注意 `qmemcpy` 是拷贝，不是引用。
  
但注意：`qmemcpy(lpOutBuffer, lpBaseAddress, 0xC84)` 每次调用都拷贝，所以如果 `lpBaseAddress` 指向一个全局 `UpdateRects`，需要保证在调用前已更新。这可以在 `sub_100157C0` 调用 `sub_10020710` 之前更新全局变量，或者用回调分支。

回调分支更干净：`dword_1004859C(0, lpOutBuffer)` 直接在调用时填充，不需要额外的全局状态同步时机问题。

不过，回调分支要求 `dword_10048580 != 0 && dword_10048584 == 0`。如果原程序默认走 IOCTL（`dword_10048580 == 0`），我们改全局变量可能会影响其他逻辑。需要谨慎。

最安全、最小的改动仍然是：在 `sub_100157C0` 的调用点替换 `call sub_10020710` 为 `call MyComputeDirty`。这样完全不动 `sub_10020710` 的内部状态机，也不依赖全局变量。

但用户给了这个函数，可能想讨论是否可以利用它。需要说明：
- `sub_10020710` 是脏矩形的**统一读取入口**，有 3 个后端。
- 对帧差方案，推荐仍然在调用点替换；如果想复用 `sub_10020710` 的分发逻辑，可以通过设置全局变量让它走回调分支，由回调返回帧差结果。
- 注意 `lpBaseAddress` 分支是 `qmemcpy` 拷贝，需要保证源数据在调用时已更新；回调分支是调用时填充，更自然。
- 还要注意 `sub_10020710` 的返回值语义：成功返回 1，失败返回 0。帧差无变化时，可以返回 1 但 `count=0`，让下游 `sub_10013B40` 的 `if (!*(DWORD*)Src)` 跳过编码；或者返回 0，让 `sub_100157C0` 走“失败”分支（但那样会触发重试和 `sub_1000FFE0`，可能不合适）。所以帧差无变化时应返回 1 且 `count=0`。

需要组织回答：
1. 重新定位 `sub_10020710`：它既是源（对上层），又是汇聚（对三个后端）。
2. 三个分支的特点和调用条件。
3. 对帧差方案的影响：两种替换方式（调用点替换 vs 利用回调后端）。
4. 注意点：返回值语义、全局变量状态、线程安全。

还要结合之前的 MASM 方案：之前是把 `0x264` 和 `0x2C4` 的 `call sub_10020710` 改成 `call MyComputeDirty`。现在有了 `sub_10020710` 的实现，可以确认这个替换是可行的，因为 `sub_10020710` 的签名就是 `BOOL __cdecl (LPVOID lpOutBuffer)`，与 `MyComputeDirty` 一致。

另外，`sub_10020710` 的 `0xC84` 大小确认了 `UpdateRects` 布局，之前推断正确。

还可以讨论：`dword_10048580`、`dword_10048584`、`lpBaseAddress`、`dword_1004859C`、`hDevice` 这些全局变量的含义，以及是否可以通过修改它们来切换后端。但信息有限，只能推测。

注意：`qmemcpy` 是编译器内联的 memcpy，不是特殊函数。

回答结构：
1. 函数定位修正：它是“脏矩形统一读取入口/多后端汇聚器”，既是源又是汇聚。
2. 三个后端分支的条件与特点。
3. 对帧差方案的影响：
   - 方案 A：调用点直接替换（推荐，最小改动）。
   - 方案 B：利用回调后端（设置全局变量，让 `sub_10020710` 调回调填充帧差结果）。
   - 方案 C：利用共享内存后端（设置 `lpBaseAddress` 指向全局 `UpdateRects`，但需注意拷贝时机）。
4. 返回值语义与无变化帧的处理。
5. 注意事项：全局变量状态、线程安全、其他调用者。

需要简洁但完整。

</details>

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

<details><summary>思考</summary>

用户问的是：对于 `__cdecl` 函数，只要重定向函数的签名正确，是否可以直接改 `call` 的目标地址（相对偏移）？

这是一个关于 x86 调用约定和二进制补丁的问题。需要仔细回答。

关键点：
1. `__cdecl` 的调用约定：参数从右到左压栈，调用者清理栈。这意味着 callee 不需要知道参数个数来清理栈，调用者 `add esp, N` 在 call 之后。
2. 所以对于 `__cdecl`，callee 的签名是否"正确"其实不影响栈平衡——因为栈由调用者清理。但影响的是：
   - 参数如何被 callee 读取（callee 通过 `[esp+4]`, `[esp+8]`... 读参数）
   - 返回值在 `eax`
   - 如果 callee 写入了错误的参数偏移，可能读错数据，但栈平衡不受影响
3. 直接改 `call rel32` 是可行的，只要：
   - 新函数与原函数**参数个数和类型兼容**（callee 按相同偏移读取参数）
   - **返回值语义兼容**（eax）
   - **调用约定一致**（都是 `__cdecl`，都是调用者清栈）
   - **副作用兼容**（新函数不会破坏调用者期望的其他寄存器/状态）
   - **目标地址在 rel32 范围内**（±2GB）
4. 但有几个坑：
   - **`__usercall`/`__userpurge` 等非标准调用约定**：参数可能通过寄存器传递（如 `@<eax>`, `@<ecx>`），改 call 地址后新函数必须也按相同寄存器读参数。原 `sub_10020710` 是 `__cdecl`（`BOOL __cdecl sub_10020710(LPVOID lpOutBuffer)`），参数在栈上 `[esp+4]`，OK。
   - **`__thiscall`**：ecx 传 this，改 call 地址后新函数也要按 thiscall 或显式从 ecx 读。
   - **返回值**：`__cdecl` 返回 eax，新函数也返回 eax。
   - **浮点/结构体返回**：可能用 `st0` 或隐藏指针，需一致。
   - **栈清理**：`__cdecl` 调用者清，`__stdcall` callee 清。如果原函数是 `__cdecl` 但新函数是 `__stdcall`，会双重清栈导致崩溃。必须保持一致。
   - **`call` vs `jmp`**：如果新函数最后 `ret`，用 `call` 直接改 rel32 即可；如果新函数是尾调用且想复用原函数的 `ret`，可以 `jmp`。对于 `call rel32`，改成 `call newfunc` 最自然。
   - **rel32 范围**：新函数必须与原 call 指令在 ±2GB 内，否则需要 trampoline（`jmp [addr]` 或 `push addr; ret`）。
   - **寄存器易失性**：`__cdecl` 规定 eax/ecx/edx 易失，ebx/esi/edi/ebp 需保存。新函数如果破坏了 ebx/esi/edi 而没恢复，调用者可能依赖它们（尤其原函数被内联优化时）。虽然标准约定说 callee 保存，但原函数的调用点可能依赖某些"被调用者保存"寄存器在 call 后保持——如果新函数遵守约定，就没问题。
   - **异常/SEH**：如果原函数有 SEH 帧，改 call 地址可能影响展开；一般新函数自己处理。
   - **`__usercall` 特例**：前面代码里有 `sub_100157C0@<eax>`、`sub_100144D0@<eax>` 这种 `__usercall`，参数通过 eax/ecx 传，不能简单当 `__cdecl` 处理。
5. 对于 `sub_10020710` 的具体情况：
   - 原型 `BOOL __cdecl sub_10020710(LPVOID lpOutBuffer)`，参数在栈 `[esp+4]`，返回 eax。
   - 新函数 `int __cdecl MyComputeDirty(struct UpdateRects *out)` 签名兼容。
   - 直接改 `call sub_10020710` 的 rel32 为 `call MyComputeDirty` 是**可行**的。
   - 注意：`sub_10020710` 可能被多处调用（不只 `sub_100157C0`），只改特定调用点的 rel32 只影响该调用点，这是"直接改 call 地址"相对"改函数入口"的优势。
6. 还要考虑：如果改的是**函数入口**（即 `sub_10020710` 开头改 `jmp`），那会影响所有调用者；如果改的是**某个 call 指令的 rel32**，只影响该调用点。用户问的是"改 call 的函数地址"，应该是指后者。
7. `__cdecl` 下，直接改 call 目标后，新函数需要：
   - 从 `[esp+4]` 读参数（因为 call 压入了返回地址）
   - 用 `ret` 返回，不清理参数（调用者 `add esp, N`）
   - 返回值放 eax
8. 如果新函数是 C 函数 `__cdecl`，编译器自动生成正确的读参和 ret，所以签名正确即可。
9. 但要注意**名字修饰**和**导出**：如果是 DLL 导出，直接改 call 地址到另一个模块的函数，需要该函数地址固定（ASLR 下需运行时计算 rel32，不能硬编码）。所以实际实现通常用 trampoline 或运行时补丁。
10. 还有一个细节：**原函数可能有多个返回路径**，但改 call 地址不关心这个，新函数自己返回。
11. **栈对齐**：x86 下 `__cdecl` 调用前栈对齐通常 4 字节，新函数如果用了 SSE 可能需要 16 字节对齐，但这是函数内部的事，调用者不变。Windows 的 `__cdecl` 在 x86 下不强制 16 字节对齐（除非编译器选项），一般没问题。
12. **参数大小**：原函数 `LPVOID` 4 字节，新函数 `struct UpdateRects*` 4 字节，一致。
13. **调用者期望的副作用**：原 `sub_10020710` 会读全局变量、可能调 `DeviceIoControl`；新函数不读这些，这是"替换"的目的，但需确认调用者不依赖这些副作用（如时间戳、日志）。从 `sub_100157C0` 看，它只用返回值和 `OutBuffer` 内容，不依赖其他副作用。

总结回答：
- **原则上可以**，前提是：调用约定一致（都 `__cdecl`）、参数布局一致、返回值语义一致、新函数遵守 callee-saved 寄存器约定、rel32 范围内、调用者不依赖原函数特有副作用。
- **`__cdecl` 的优势**：调用者清栈，所以即使参数个数不同，栈也不会崩（只是新函数读错参数），但为了正确性仍需签名一致。
- **风险点**：`__stdcall`/`__thiscall`/`__usercall` 不能混用；rel32 范围；多调用点影响范围；ASLR；副作用。
- 对 `sub_10020710` 具体：可行，`MyComputeDirty` 用 `__cdecl` 且签名 `BOOL(int/struct UpdateRects*)` 即可；只改 `0x264`/`0x2C4` 两个 call 的 rel32，不影响其他调用者。

需要给出结构化的回答，包括：
1. 直接回答：可以，但有条件
2. `__cdecl` 为什么特别适合
3. 必须满足的条件清单
4. 具体到 `sub_10020710`
5. 风险与注意事项
6. 实现建议（运行时计算 rel32，不要硬编码）

用户可能想要一个简洁但完整的答案。用中文。

</details>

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
