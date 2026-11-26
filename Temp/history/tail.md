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
