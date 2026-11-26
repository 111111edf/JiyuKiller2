# Core

机房工具箱 2.0 的公共核心静态库（`StaticLibrary`，v143 工具集，C++17，Unicode，静态 CRT）。
为 `Main` 等项目提供窗口 / 进程 / 注册表 / 网络 / 图片等公共能力；视频 / 音频
播放由同级 `Media` 模块提供。

## 目录结构

```
Core/
├─ Core.vcxproj                  项目文件（.filters 为解决方案资源管理器的分类）
├─ base_config.h                 平台与编译器配置入口（转引 build/ 下的配置头）
├─ Strdef.h                      全局字符串名、DLL 名等常量
├─ core.h                        聚合头（当前无引用，保留作便利入口）
├─ base_export.h                 导出宏（仅 COMPONENT_BUILD 下有意义，静态库未使用）
│
├─ build/                        配置头与预编译头骨架（注意：不是构建产物目录）
│   ├─ build_config.h            OS / 编译器 / 架构判定
│   ├─ defines.h                 通用宏
│   ├─ winsdk_config.h           SDK 版本、WIN32_LEAN_AND_MEAN 等
│   └─ stdafx.h / stdafx.cpp     预编译头骨架
│
├─ main/                         业务主干
│   ├─ main.h                    对外接口、全局状态声明、共享帧行距（ShareFrameStride）
│   ├─ custom_util.h             兼容聚合头：只转发下面的具体头，供 Main 既有调用点使用
│   ├─ main.cpp                  初始化 / 功能开关 / 服务控制 / 自身提权 / 全屏窗口处理
│   ├─ vars.cpp                  全局变量定义
│   ├─ CallBacks.cpp             键盘钩子、定时器回调
│   ├─ ControleeCleanup.h/.cpp   受控端残留进程与服务清理
│   ├─ ErrorText.h/.cpp          CORE_* 错误码 / Windows 异常码 -> 中文文案
│   ├─ Injecter.cpp              远程注入、共享内存与 DIB 帧缓冲、远程调用封装
│   └─ modifyvideostream.cpp     监控画面改写（视频 / 静态图片）
│
├─ utils/                        通用工具（按职责划分）
│   ├─ Tool.h/.cpp               时间、哈希、路径、按键名等零散工具（字符串替换已下沉到 Base）
│   ├─ System.h/.cpp             系统版本、令牌、UIAccess、窗口枚举与全屏判定
│   ├─ UIAccess.cpp              UIAccess 相关实现
│   ├─ FilePath.cpp              已知文件夹路径
│   ├─ CustomhKey.h/.cpp         快捷键（注册表）配置
│   ├─ stringtable.h/.cpp        UTF-8 字符串表
│   ├─ NetWork.h/.cpp            网段 / IP 段存活扫描
│   ├─ Protect.h/.cpp            进程保护
│   ├─ ThreadTimer.h/.cpp        定时器线程
│   └─ ZipUtils.h/.cpp           内存 / 资源 ZIP 读写（依赖 third_party/miniz）
│
├─ image/                        位图工具（picture_util）
│
├─ third_party/                  第三方代码，只读，不要修改（不在本项目分栏中展开）
│   └─ miniz/                    zip / unzip 实现
```

视频 / 音频播放已独立到同级 `Media` 模块（`Media/media/media.h`、`Media.lib`）；
Core 只通过 `Media` 的公共头使用 `FFPlayer`，不再持有 FFmpeg 解码库。

## 包含（include）约定

1. **一方头文件一律以项目名称为根**，与 `Base/`、`Public/` 一致：

   ```cpp
   #include "Core/utils/Tool.h"
   #include "Core/main/main.h"
   #include "Base/win32/process_util.h"
   #include "Public/ShareMemory.h"
   ```

   不使用 `"Tool.h"` 这类同目录相对包含，也不依赖 `.\`、`.\miniz` 这类隐式搜索路径。
   这样任何文件都能从解决方案根（`..\`）被包含，同一行在 Core 自身与 Main 中都成立。

2. **第三方按 `Core/third_party/...` 引用**，避免依赖 include 目录顺序：

   ```cpp
   #include "Core/third_party/miniz/unzip.h"
   ```

   FFmpeg 头文件与解码库已移到 `Media/3rdparty/ffmpeg`，由 `Media/media/media.cpp`
   内部包含；Core 的公共头与源码都不再包含 FFmpeg 头文件。

3. **头文件自足**：每个头文件显式包含自己用到的标准库头，不依赖其他头文件的传递包含。

4. **包含目录只有 3 个**（见 `Core.vcxproj` 的 `AdditionalIncludeDirectories`）：

   | 目录 | 用途 |
   | --- | --- |
   | `$(ProjectDir)` | Core 内部相对包含 |
   | `$(ProjectDir)..` | 解决方案根，使 `Core/…`、`Media/…`、`Base/…`、`Public/…` 成立 |
   | `$(ProjectDir)third_party\miniz` | miniz 源码内部的 `"zlib.h"` 等 |

   原 `.\include`、`.\include\Base` 两个目录并不存在，已移除。

## 关键约定（跨模块契约）

`main/` 里有几处约定同时被 `Core`、`Hook`（注入侧）、`Main`（界面侧）使用，改动时必须一起看：

1. **共享内存帧布局**：修改画面用的 24bpp 帧固定在共享内存 `(sizeof(ShareMain) + 3) & ~3` 偏移处，
   行距一律用 `Main::ShareFrameStride(宽)`（定义在 `main/main.h`）计算，不要在任何调用点手写
   `(宽 * 3 + 3) & ~3`。`ShareMain::Stride` 只是记录值，读取时应重算。
   `Hook/helper/helper.cpp` 用 `CreateDIBSection` 映射同一块缓冲，GDI 取行规则与之一致。
2. **`WM_ONVIDEOFRAME`**：定义在 `Core/build/defines.h`（与 `WM_SETOWNER` 等跨模块消息放在一起），
   由 `main/modifyvideostream.cpp` 投递、`Main` 的窗口过程接收；`wParam` 是帧回调函数地址。
   `Main/src/Common/CustomDefines.h` 不再重复定义它，避免两处维护。
3. **字符串替换**：需要 C 字符串形态的“全部替换”时用 `nbase::C_StringReplaceAll`
   （`Base/util/string_util.h`），返回 `malloc` 分配的缓冲，调用方负责 `free`。
   `Core/utils/Tool.*` 不再提供 `ReplaceAllW/A`。
4. **控制端功能开关**：`FeatureType` 到“共享内存字段 + 本地状态”的映射只在 `main/main.cpp` 的
   `kFeatureBindings` 表里写一份；新增功能只加一行，`SetFeatureofControler` 与 `ResumeSettings`
   都会自动覆盖。
5. **`custom_util.h`**：仅为兼容 `Main` 的既有包含而保留，内容是对
   `ControleeCleanup.h` / `ErrorText.h` / `utils/System.h` 的转发。新代码请直接包含具体头。

## Media

视频 / 音频播放封装、FFmpeg 解码库和 DirectSound 输出均位于同级 `Media` 模块：

- 公共头：`Media/media/media.h`（FFPlayer，pimpl，不包含 FFmpeg 头文件）；
- 解码库：`Media/3rdparty/ffmpeg`；
- 声音输出：`Media/media/directsound.h/.cpp`；
- 构建产物：`Media.lib`。

Core 的 `main/modifyvideostream.cpp` 通过 `Media/media/media.h` 使用 `FFPlayer`；
Core 自身不再编译 FFmpeg / video_util。详细说明见 `Media/README.md`。

## 构建

在解决方案 `机房工具箱2.0.sln` 中构建即可；单独构建本工程（需 VS 开发者环境）：

```bat
call "...\VC\Auxiliary\Build\vcvars64.bat"
MSBuild Core.vcxproj /p:Configuration=Release /p:Platform=x64
```

四种配置（Debug/Release × Win32/x64）均已验证可编译。

输出位置：解决方案构建时为 `$(SolutionDir)Lib\{Win32|Win32_d|x64|x64_d}` 与 `Temp\Core\…`；
直接构建本 `.vcxproj` 时（`$(SolutionDir)` 为空）会落在 `Core\Lib\`、`Core\Temp\`。

## 注意事项

- **FFmpeg 解码库只属于 `Media/3rdparty/ffmpeg`**：`Media.vcxproj` 的 include
  目录指向 `3rdparty\ffmpeg`，`Main` / `Core` 不再需要 FFmpeg 头文件路径。
  调整 `Media/3rdparty` 位置时只需同步 `Media.vcxproj`。
  注：`Core/third_party/miniz` 仍由 `ZipUtils.h` 通过完整路径使用。
- `..\Public\ShareMemory.{h,cpp}` 位于 Core 之外，仍作为本项目的一部分参与编译。
- `build/` 是配置头目录，与构建产物（`Lib/`、`Temp/`）无关，切勿混用。
