# 机房工具箱 2.0 · 文档索引

本目录只包含**参与生成程序**的部分的文档；排除项与原因见 `11-excluded.md`。

| 文档 | 说明 |
| --- | --- |
| [00-overview.md](00-overview.md) | 解决方案总览：包含/排除清单、架构、构建、部署、文档索引 |
| [01-base.md](01-base.md) | `base.lib`：Win32 基础设施（消息循环、线程、网络、文件、加密、压缩） |
| [02-core.md](02-core.md) | `Core.lib`：功能开关、远程命令报文、注入、画面改写、清理 |
| [03-media.md](03-media.md) | `Media.lib`：FFmpeg `FFPlayer` 与 DirectSound 输出 |
| [04-duilib.md](04-duilib.md) | `DuiLib.lib`：界面库（窗口、XML、控件、渲染） |
| [05-ui-components.md](05-ui-components.md) | `ui_components.lib`：CEF 控件、文件列表、窗口管理等扩展 |
| [06-cef-wrapper.md](06-cef-wrapper.md) | `libcef_dll_wrapper.lib`：CEF 109 封装层、链接契约、运行时部署 |
| [07-main.md](07-main.md) | `Main.exe` / `Main.dll`：入口、UI、页面、复合控件、Lua、资源 |
| [08-hook.md](08-hook.md) | `Hook.dll`：注入学生端、BitBlt 画面替换、脏矩形与窗口过滤 |
| [09-libinjecter.md](09-libinjecter.md) | `libInjecter.lib`：远程内存/调用、特征码、IAT、E8 改写 |
| [10-shared-source.md](10-shared-source.md) | `Public/ShareMemory` 与 `Logger/LiteLog`：共享内存契约与日志 |
| [11-excluded.md](11-excluded.md) | 排除项逐条说明（Cpl-Test、Drv、示例、测试、缓存等） |
| [12-script.md](12-script.md) | Main 的 Lua 脚本系统：双向接口、沙箱、确认层、异步网络、API 扩展点与测试 |

## 推荐阅读顺序

1. **想快速了解项目**：`00-overview.md` → `07-main.md` → `08-hook.md`；
2. **要改界面**：`04-duilib.md` → `05-ui-components.md` → `07-main.md`；
3. **要改注入/协议**：`09-libinjecter.md` → `08-hook.md` → `02-core.md` → `10-shared-source.md`；
4. **要构建/排错**：`00-overview.md` 第 7-8 节 → 对应模块的"构建与验证"。

## 文档约定

- 代码位置统一写成 `相对路径:行号`；
- "当前"指本仓库当前提交的代码状态；
- 标注"待确认"的内容是代码中未找到直接证据、需要实际运行/抓包验证的点。
