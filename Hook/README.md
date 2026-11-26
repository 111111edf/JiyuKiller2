# Hook

极域电子教室（Mythware）学生端的注入 DLL（`DynamicLibrary`，v143 工具集，C++17，Unicode）。
职责：在学生端进程内改写/拦截采集与广播链路，使控制端看到的是本机共享内存里的替代画面（`ShareMain` + 像素数据），并拦截若干远程控制动作与窗口消息。

## 目录结构

```
Hook/
├─ Hook.vcxproj            项目文件（Win32 / x64）
├─ Hooks.h / Hooks.cpp     加载流程、全部 Hook 实现、特征码定位
├─ WindowFilter.h/.cpp     WM_DISPLAYCHANGE 过滤（顶层窗口子类化）
├─ apidefines.h/.cpp       各 Hook 的函数原型、原始函数指针、特征码结果
├─ helper.h / helper/      极域相关小工具（屏幕尺寸、脏矩形填充）
├─ hook_guard.hpp          Hook 生命周期守卫（在途计数，卸载安全）
├─ exports.cpp             导出函数（Init / UnInit / Refush）
├─ original_dll/           分析用原始 libTDDesk2.dll 与其 IDA 数据库（不参与构建）
└─ 3rdparty/minhook/       MinHook
```

特征码扫描、IAT 改写、E8 call 改写复用 `libInjecter\RemoteMem`（`Pattern.*` / `IAT.*` / `call.*`）。

## 目标进程与模块

| 模块 | 用途 |
|---|---|
| `StudentMain`（主程序） | 广播窗口化特征码定位 |
| `libTDDesk2.dll` | 屏幕广播 / 实时监控：采集 → 脏矩形 → 编码 → 发送 |
| `libTDMaster.dll` | 锁定输入、模拟输入 |

## 采集与编码主链（libTDDesk2，已用反汇编核对）

```
sub_100157C0（采集线程主循环）
  ├─ 事件分支   sub_10021AC0 → sub_100144D0(Src = 1 个 RECT)
  ├─ 超时分支   sub_10020710(OutBuffer) → sub_100144D0(OutBuffer)
  └─ 旁路       sub_10013870（a1+656 != 0）
sub_100144D0（编码入口）
  └─ sub_10013B40（脏矩形求交/并集 → 区域集合 → 逐块编码）
       ├─ sub_1000FF30(&rc1, &fmt)          取容器矩形与位深
       ├─ 变更则 sub_100210B0 / sub_100229A0 重建，CopyRect(this+0xF0, &rc1)，this+0x100 = fmt
       ├─ 每个脏矩形 IntersectRect(&dst, this+0xF0, &rect) → sub_10024010 并入 this+0x26C
       └─ 逐块编码，帧头 CopyRect(v8+0x0C, this+0xF0)
```

关键结构：

- `UpdateRects{ DWORD count; RECT rects[200]; }`，`sizeof = 0xC84 = 3204`；`count == 0` 时 `sub_10013B40` 直接跳过编码。
- 容器矩形在对象 `+0xF0`（即 `+240`），位深在对象 `+0x100`（即 `+256`）；输出帧头（`*(obj+0xDC)`）的 `+0x0C` 由容器矩形复制而来。

## 已安装的 Hook

| Hook | 位置 | 方式 | 作用 |
|---|---|---|---|
| `Hook_BitBlt` | `gdi32!BitBlt` | MinHook | 把目标内存 DC 的画面替换为共享内存视频帧 |
| `Hook_sub10020710` | `sub_100157C0+0x264`、`+0x2C4` 两处 `call` | 特征码 + `SetCallTarget` | 脏矩形改为全屏 |
| `Hook_CreateWindowExW/A` | `user32!CreateWindowExW/A` | MinHook | 新窗口创建后补挂 `WM_DISPLAYCHANGE` 过滤 |
| `Hook_SetWindowLongW/A` | `user32!SetWindowLongW/A` | MinHook | 阻止外部子类化顶掉过滤过程（`GWLP_WNDPROC`）；并处理 `GWL_EXSTYLE` 去置顶 |
| `WindowFilter`（非 API Hook） | 顶层窗口的窗口过程 | `SetWindowLongPtr(GWLP_WNDPROC)` | 拦截 `WM_DISPLAYCHANGE` |

两处 `call sub_10020710` 分别由 `libTDDesk2_sub_100157C0_call1` + 44、`_call2` + 50 定位；
用 `call1` + 50 会落到下一条指令的 `0xC4` 上，`SetCallTarget` 会因操作码不是 `E8` 静默失败（已修，见 `libInjecter\README.md` 的回归用例）。

### WM_DISPLAYCHANGE 过滤（`WindowFilter`）

载入后拦截本进程所有顶层窗口的 `WM_DISPLAYCHANGE`，卸载时还原。

- **安装**：`WindowFilter::Install()`（`Load()` 内、Hook 启用之后）用 `EnumWindows` 枚举本进程已有顶层窗口（按 `GetWindowThreadProcessId` 过滤 PID），逐个 `SetWindowLongPtr(GWLP_WNDPROC)` 挂过滤过程。
- **新窗口**：`Hook_CreateWindowExW/A` 在创建成功后调用 `OnWindowCreated()` 补挂，覆盖载入之后创建的窗口。
- **防顶掉**：`Hook_SetWindowLongW/A` 对已挂窗口的 `GWLP_WNDPROC` 设置转给 `OnSetWindowProc()`——记录对方的过程并保持过滤，对方过程仍会在其它消息里被转发。
- **范围**：只处理顶层窗口（`GWL_STYLE & WS_CHILD == 0`）。系统只把 `WM_DISPLAYCHANGE` 广播给顶层窗口（含 `WS_POPUP` 的对话框），子窗口不会直接收到。
- **语义**：命中 `WM_DISPLAYCHANGE` 直接返回 0，不调用原窗口过程；其它消息（含 `WM_NCDESTROY`）原样转发；窗口销毁时清理登记。
- **卸载**：`WindowFilter::Uninstall()`（`UnLoad()` 开头）还原仍在过滤的窗口过程（当前过程已不是过滤过程则跳过）；还原失败时保留登记，过滤过程继续转发，窗口不会被"打死"。
- **已知限制**：由不经过 `CreateWindowEx*` 的内部路径创建的窗口（如部分 `CreateDialog*` 系列）不会被自动补挂；若这类窗口需要覆盖，需补充对应 Hook。

## 公共工具

`FindIAT` / `GetIATValue` / `SetIATValue`、`GetPatternAddr` / `FindPattern` / `ParsePattern`、`GetCallTarget` / `SetCallTarget`
已集中到 `libInjecter\RemoteMem`（`IAT.*`、`Pattern.*`、`call.*`），详见 `libInjecter\README.md`。

| 函数 | 原问题 | 现状 |
|---|---|---|
| `FindIAT` | 返回槽内已解析的函数地址，`SetIATValue` 当成槽地址去写 → 改 API 代码段 | 返回槽位地址；无 `OriginalFirstThunk` 时跳过 |
| `GetIATValue` | 把空指针当缓冲区 → 恒失败 | 传 `&p` |
| `SetIATValue` | 把指针值当缓冲区地址 → 写进目标函数开头 4 字节机器码 | 传 `&pNew` |
| `GetPatternAddr` | 未命中时返回 `offset`（44/50）→ 调用方解引用崩溃 | 未命中/越界返回 `nullptr` |
| `FindPattern` | 特征码比节长时下溢、循环少一、空特征码匹配节首 | 已修（见 `libInjecter\README.md`） |
| `SetCallTarget` | 直接解引用、无 ±2GB 校验、无指令缓存刷新 | 已修（同上） |

## 校验

- **端到端（真实 32 位进程）**：`Temp\e2e\`（假 `libTDDesk2.dll` + `Local\ShareData` + 打过共享内存名的 `Hook_test.dll`），
  调用 `Init()` / `UnInit()` 后：
  ```
  Init() = 0 (0 = ok)
  loaded   : display=0 ret=0     // 载入前创建的窗口，载入后 WM_DISPLAYCHANGE 被拦截
  unloaded : display=1 ret=123   // 卸载后原窗口过程恢复、消息恢复投递
  RESULT: PASS
  ```
  同一用例还覆盖：载入后新建窗口被拦截；应用自行 `SetWindowLongPtr(GWLP_WNDPROC)` 子类化后过滤仍保持、新过程仍收到其它消息；
  卸载后 `wndSubclass` 还原为 `AltWndProc`；卸载后新建窗口不再被过滤。
- 构建：`MSBuild Hook.sln /t:Hook /p:Configuration=Release /p:Platform=x86`。
