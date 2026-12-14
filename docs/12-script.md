# Lua 脚本系统（Main）

本文档描述 `Main/src/Script/` 的脚本运行时：C++ 与 Lua 的双向接口、沙箱、高风险操作确认、
异步网络、测试脚本，以及**动态扩展 API 的预留位置**。

主程序本身的入口、页面与资源见 [07-main.md](07-main.md)；本文只讲脚本层。

## 1. 定位与文件清单

脚本层不是独立的可选组件：`MainWindow` 在主窗口初始化时创建运行时（VM、沙箱、API、确认层），
但**不自动加载任何 `.lua`**。业务入口是 C++ 显式调用 `ScriptRuntime::Get().EnableScript(...)` /
`DisableScript(...)`，对应脚本里的固定事件 `OnEnable` / `OnDisable`。

| 文件 | 职责 |
| --- | --- |
| `ScriptTypes.*` | 跨边界值 `ScriptValue`（nil/bool/int/number/UTF-8 string/table）与 `IScriptDispatcher` |
| `ScriptEngine.*` | `lua_State` 生命周期、`EnableScript`/`DisableScript` 入口、沙箱/API 装配、C++→Lua、`EmitEvent`、错误与 traceback、重入保护 |
| `ScriptSandbox.*` | 标准库裁剪、受限 `load/require` |
| `ScriptGuard.*` | 高风险操作授权（会话内缓存）与 `IConfirmSink` |
| `ScriptApi.*` | `jk` 命名空间、注册入口、注册期辅助函数、**API 扩展点** |
| `ScriptApiHost.*` | `jk.host`：宿主能力 |
| `ScriptApiFile.*` | `jk.file`：受控文件 |
| `ScriptApiNet.*` | `jk.net`：受控异步 HTTP(S) |
| `ScriptApiEvent.*` | `jk.event.register/unregister`（固定函数） |
| `ScriptEvents.*` | 事件类型表、固定入口事件名（`OnEnable/OnDisable`）、**事件扩展点** |
| `ScriptEventBus.*` | 事件订阅、C++ 触发、回调分发 |
| `ScriptEventTemplate.*` | **新增事件类型的模板（默认不启用）** |
| `ScriptClasses.*` | `jk.Process`：Lua 可见的 C++ 类（LuaBridge） |
| `ScriptApiTemplate.*` | **新增 API 模块的模板（默认不注册）** |
| `ScriptCatalog.*` | 列出脚本根目录顶层 `*.lua`（不递归；供插件列表使用） |
| `ScriptMetadata.*` | 解析脚本顶部 `@title` / `@comment` 元数据（容忍常见拼写错误） |
| `ScriptConfirmOverlay.*` | 主窗口内的模态确认层（`Main.xml` 浮动层） |
| `ScriptDispatcher.*` | 后台结果投递到 UI 线程 |
| `ScriptRuntime.*` | 组合根：`ScriptGuard + ScriptEngine + 确认层 + 投递器` |
| `App/HostBridge.*` | 宿主能力门面（`Main::Init/UnInit`、取控制端 PID、打开视频） |

## 2. 初始化与生命周期

```cpp
// MainWindow::InitWindow（MainWindow.cpp）
ConfirmOverlay = std::make_unique<script::ScriptConfirmOverlay>(this);
ScriptDispatcher_ = std::make_shared<script::ScriptDispatcher>(m_hWnd);
script::ScriptEngine::Options scriptOptions; // scriptRoot 为空 = <程序目录>\scripts
std::string scriptError;
if (!script::ScriptRuntime::Get().Initialize(
        ScriptDispatcher_, ConfirmOverlay.get(), scriptOptions, &scriptError)) {
    LOG_ERROR_T("SCRIPT", "初始化失败：%s", scriptError.c_str());
}
```

| 参数 | 说明 |
| --- | --- |
| `dispatcher` | `std::shared_ptr<IScriptDispatcher>`，不能为空；HTTP 完成回调靠它回到 UI 线程 |
| `confirmSink` | `IConfirmSink*`；`nullptr` 时文件/网络操作一律拒绝 |
| `options.scriptRoot` | 空 = `<程序目录>\scripts`；否则为绝对目录 |
| `options.sandbox` | 生产必须为 `true` |
| `error` | 失败原因（UTF-8） |

规则：

* 只能在 UI 线程调用；`ScriptEngine` 非线程安全。
* `ScriptRuntime` 是进程单例，成功初始化一次；重复调用返回“已经初始化”。
* 关闭顺序：`MainWindow::~MainWindow` 最前面 `ScriptRuntime::Get().Shutdown()`，先取消挂起请求、
  释放回调引用，再 `lua_close`；之后才释放确认层与投递器。
* `ScriptRuntime::Get().Engine()` 返回裸指针，`Shutdown` 后失效。

### 2.1 脚本入口（固定事件）

C++ 侧不再直接以 `LoadScript` 作为业务入口，而是：

```cpp
script::ScriptRuntime& rt = script::ScriptRuntime::Get();
std::string error;
rt.EnableScript(L"...\\scripts\\test.lua", &error);    // 加载 + 调用 OnEnable
rt.DisableScript(L"...\\scripts\\test.lua", &error);   // OnDisable + 清理订阅 + 卸载
```

| 行为 | 说明 |
| --- | --- |
| `EnableScript(filePath)` | 以文件主名（去扩展名）作为模块名；加载后调用固定事件 `OnEnable`；`OnEnable` 必须存在，否则回滚加载并返回错误 |
| `DisableScript(filePath)` | 调用固定事件 `OnDisable`（存在时；失败也继续卸载）；清理该脚本的事件订阅；卸载模块 |

固定事件是模块表上的点调用函数：

```lua
local M = {}
function M.OnEnable()  -- 启用：注册事件、初始化资源
end
function M.OnDisable() -- 禁用：取消订阅、释放资源（模块即将卸载）
end
return M
```

`LoadScript` / `UnloadScript` 保留为底层能力（工具、测试、内部加载）；业务入口应使用
`EnableScript` / `DisableScript`。

## 3. C++ → Lua

```cpp
script::ScriptRuntime& rt = script::ScriptRuntime::Get();
std::string error;

// 业务入口：加载 + OnEnable
rt.EnableScript(L"...\\scripts\\test.lua", &error);

// 模块函数 / 方法 / 全局函数
std::vector<script::ScriptValue> results;
rt.CallModule("test", "RunAll", { script::ScriptValue(1) }, false, &results, &error);
rt.CallModule("test", "Tick", { script::ScriptValue(100) }, true, &results, &error);
rt.CallGlobal("GlobalAdd", { script::ScriptValue(1), script::ScriptValue(2) }, &results, &error);

// 触发脚本事件（jk.event.register 订阅的回调）
rt.EmitEvent("message", script::ScriptValue("hello"), { script::ScriptValue(7) }, &error);

// 业务出口：OnDisable + 卸载
rt.DisableScript(L"...\\scripts\\test.lua", &error);
```

`ScriptValue` 支持 `Nil / Boolean / Integer / Number / String / Table`：

* 参数表限 16 层、1024 项；返回值逐项转换，超限报错而不是截断。
* 表键只接受字符串或整数；其它键跳过。
* 所有入口都有重入保护；脚本执行中再次 `Load/Call` 返回“脚本引擎正忙”。

底层 `LoadScript(name, path)` / `UnloadScript(name)` 仍可用于工具与测试；它们不调用
`OnEnable` / `OnDisable`，也不改变“业务入口”的语义。

异步回调使用 `RetainFunction / RunFunction / ReleaseFunction`（`ScriptApiNet` 内部使用），
C++ 不需要长期保存 Lua 函数引用。

## 4. Lua → C++

### 4.1 `jk.host`

| Lua 调用 | 返回 |
| --- | --- |
| `jk.host.target_pid()` | `integer` |
| `jk.host.set_target_pid(pid)` | `boolean \| nil, err`；`pid` 必须 1..0xFFFFFFFF |
| `jk.host.find_process(name)` | `integer \| nil`；`name:string` |
| `jk.host.injected()` | `boolean` |
| `jk.host.start_inject()` / `jk.host.end_inject()` | `boolean` |
| `jk.host.set_feature(name, enabled)` | `boolean \| nil, err`；`name:string, enabled:boolean` |
| `jk.host.set_pause(paused)` | `boolean`；`paused:boolean` |
| `jk.host.paused()` | `boolean` |
| `jk.host.set_allow_top(enabled)` | `boolean` |
| `jk.host.set_dont_capture(enabled)` | `boolean`；涉及反截图，测试脚本默认跳过 |
| `jk.host.set_fullscreen_action(action)` | `boolean \| nil, err`；`action:string` |
| `jk.host.open_video(path)` | `boolean`；`path:string`，经文件确认 |
| `jk.host.send_shutdown(ip, action, content?, delay?)` | `boolean \| nil, err` |
| `jk.host.send_chat(ip, content)` | `boolean \| nil, err` |
| `jk.host.send_open_url(ip, url)` | `boolean \| nil, err` |
| `jk.host.send_open_program(ip, path, args?, show?, fallback?)` | `boolean \| nil, err` |
| `jk.host.send_lock_input(ip, lock, timer?, timeout?)` | `boolean \| nil, err` |
| `jk.host.send_blackscreen(ip, lock?, timeout?)` | `boolean \| nil, err` |
| `jk.host.send_unlock_blackscreen(ip)` | `boolean \| nil, err` |
| `jk.host.status()` | `table { target_pid, injected, paused, allow_top, dont_capture, modify_video, socket_inited }` |
| `jk.host.log(message)` | `nil`；`message:string` |

约定：

* `ip` 是字符串形式的 IPv4；`action` 取 `shutdown` / `reboot` / `close_window`；
  `show` 取 0..2；`timeout`/`delay` 取 0..86400。
* `jk.host` 直接调用 `Main::*`，与 UI 行为同源；不额外弹确认（远程命令视为脚本被授予的宿主能力）。

### 4.2 `jk.file`

| Lua 调用 | 返回 |
| --- | --- |
| `jk.file.read(path)` | `string \| nil, err` |
| `jk.file.write(path, data, append?)` | `true \| nil, err` |
| `jk.file.exists(path)` | `boolean \| nil, err` |
| `jk.file.list(dir)` | `table[{ name:string, is_dir:boolean }] \| nil, err` |

* `path`/`data` 都是 UTF-8 字节串；相对路径基于脚本根目录。
* 读/写上限 16MB，目录列表上限 4096 项。
* 每次外部访问都经 `ScriptGuard`；用户拒绝时返回 `nil, err`。

### 4.3 `jk.net`

```lua
local id, err = jk.net.http({
    url = "https://example.com/",   -- string，必填，仅 http/https
    method = "GET",                 -- string，可选，默认 GET
    headers = { ["X-Test"] = "1" }, -- table<string,string>，可选
    body = "",                      -- string，可选
    timeout_ms = 10000,             -- integer，可选，1000..120000
}, function(ok, resp)               -- function，必填
    -- resp = { ok, status, reason, body, headers, error }
end)
jk.net.cancel(id)
```

* 发起前先经 `ScriptGuard`（按 host 授权）；拒绝时 `http` 返回 `nil, err`。
* 请求在后台线程执行，回调经 `ScriptDispatcher` 回到 UI 线程。
* 挂起上限 8；`cancel` 只丢弃结果，不中断已发出的请求。

### 4.4 `jk.Process`（LuaBridge 类）

```lua
local p = jk.Process(pid)   -- pid: integer
p:pid()    --> integer
p:name()   --> string
p:path()   --> string
p:alive()  --> boolean
```

### 4.5 `jk.event`

| Lua 调用 | 返回 |
| --- | --- |
| `jk.event.register(eventType, callbackName)` | `true \| nil, err`；`eventType:string, callbackName:string` |
| `jk.event.unregister(eventType)` | `boolean`；未注册返回 `false` |

* `eventType` 必须已登记在 `ScriptEvents.cpp`（当前只有 `message`）；未知类型返回 `nil, err`。
* `callbackName` 必须是当前脚本模块表上的函数（如 `function M.OnMessage(...)`）；注册时校验。
* 每个脚本对每个事件类型最多一个回调；重复注册覆盖。
* C++ 触发：`EmitEvent(eventType, message, args...)`；回调参数依次为 `message, args...`。
* `DisableScript` / `UnloadScript` 会清理该脚本的全部订阅。
* 事件类型扩展见第 8.5 节与 `ScriptEventTemplate.*`。

```lua
function M.OnMessage(message, ...)
    -- message 是 C++ 传入的消息；... 是附加参数
end
jk.event.register("message", "OnMessage")
```

### 4.6 基础与预留

| 名称 | 说明 |
| --- | --- |
| `jk.version` | 字符串，当前 `"1.0.0"` |
| `print(...)` | 重定向到宿主日志（`SCRIPT` 标签） |
| **（预留）** | 新增 API 在此追加：见第 8 节与 `ScriptApiTemplate.*` |

## 5. 沙箱规则

`ScriptSandbox::Apply` + `InstallRestrictedRequire`：

* 删除 `io`、`debug`、`dofile`、`loadfile`。
* `os` 只保留 `date/time/clock/difftime` 等安全函数；删除 `execute/exit/remove/rename/tmpname/getenv/setlocale`。
* `package`：删除 `loadlib`，清空 `cpath/path/searchers`；同时删除 `package.loaded.io/debug`
  （只删全局表仍可从 `package.loaded` 取回引用）。
* `load` 被替换为只接受字符串源码、强制文本模式（拒绝二进制 chunk）。
* `require` 只允许脚本根目录下的 `.lua`：拒绝绝对路径、`..`、反斜杠穿越；模块名只允许
  字母/数字/`_`/`-`/`.`；结果缓存到 `package.loaded`。
* 脚本根目录由 `ScriptEngine::Options::scriptRoot` 决定；模块路径规范化后必须仍在根目录内。

## 6. 高风险操作确认

```text
Lua 调用 jk.file.* / jk.net.http / jk.host.open_video
  → Api::ResolvePath（文件规范化 / 网络 host 小写）
  → ScriptGuard::Authorize(kind, 脚本名, target)
      ├─ 会话缓存命中 → 直接放行
      └─ 未命中 → ScriptConfirmOverlay::Confirm（主窗口内模态层）
            ├─ 拒绝 → 返回 nil, err
            ├─ 同意 → 放行本次
            └─ 总是允许（本次运行有效）→ 写入会话缓存
```

* 授权键是 `(操作类型, 脚本名, 规范化目标)`；A 脚本的授权不能被 B 脚本复用。
* 文件目标用 `GetFullPathName` 规范化并转小写；网络目标用 host（小写）。
* “总是允许”只在内存中，进程退出即失效，不落盘。
* 没有确认界面（`confirmSink == nullptr` 或 XML 控件缺失）时一律拒绝，不会静默放行。
* 确认层是 `Main.xml` 中的浮动控件（`ScriptConfirmLayer` 等），不新建原生窗口；
  显示期间 `MainWindow` 拦截 `WM_CLOSE`，脚本任务队列延后。

## 7. 测试脚本与验证

测试脚本位于 `<程序目录>\scripts\test.lua`（配套 `lib/helper.lua`；`lib/` 是模块子目录，不出现在插件列表），入口：

```lua
M.RunAll(selfPid, filePath, httpUrl) -- 返回 { total, passed, failed, skipped, items }
M.CheckHttp()                        -- HTTP 回调后检查 200/OK
```

调用（窗口显示后）：

```cpp
std::vector<script::ScriptValue> summary;
std::string error;
script::ScriptRuntime::Get().EnableScript(scriptPath, &error);   // 加载 + OnEnable
script::ScriptRuntime::Get().CallModule(
    "test", "RunAll",
    { script::ScriptValue((int64_t)GetCurrentProcessId()),
      script::ScriptValue(std::string("test_out.txt")),
      script::ScriptValue(std::string("http://127.0.0.1:8000/")) },
    false, &summary, &error);
script::ScriptRuntime::Get().EmitEvent(
    "message", script::ScriptValue("hello"), { script::ScriptValue(7) }, &error);
script::ScriptRuntime::Get().DisableScript(scriptPath, &error);  // OnDisable + 卸载
```

独立验证程序 `Temp/ScriptProbe/`（不依赖 Main/DuiLib/Core）用 mock 宿主运行同一份 `test.lua`：

```powershell
msbuild Temp\ScriptProbe\ScriptProbe.vcxproj /p:Configuration=Release /p:Platform=x64
Temp\ScriptProbe\bin\ScriptProbe.exe
```

最近一次结果（2026-12-15）：`test.lua` 76 项（71 通过、0 失败、5 跳过），probe 自身 45 项全部通过，
本地 HTTP 回调 status=200/body=OK；`ParseScriptMetadata` 的 title/comment、拼写容错、多行值与
`ListScriptFiles` 的顶层过滤（不包含 `lib/helper.lua`）也各有独立检查。另验证了完整生命周期：

* `EnableScript(test.lua)` 调用 `OnEnable`，`OnEnable` 通过 `jk.event.register("message", "OnMessage")`
  注册事件；
* `EmitEvent("message", "hello-event", 7, "x")` 调用 `OnMessage`，回调收到
  `message="hello-event"`、参数个数 2、`first=7`、`second="x"`；
* `DisableScript(test.lua)` 调用 `OnDisable`，清理订阅并卸载模块（`HasScript("test") == false`）。

跳过项需要真实环境/人工：`start_inject/end_inject`（学生端）、`set_dont_capture`（反截图）、
`open_video`（视频文件）、`send_*` 成功路径（学生端在线）。脚本内对 `send_*` 只验证非法参数被拒绝。

## 8. 动态扩展 API（预留）

### 8.1 代码中的固定锚点

| 锚点 | 位置 | 用途 |
| --- | --- | --- |
| `[[脚本 API 扩展点]]` | `ScriptApi.cpp` 的 `RegisterAll` 末尾 | 新增模块的唯一注册位置 |
| `ScriptApiTemplate.*` | `Main/src/Script/` | 新增模块的模板（默认不注册） |
| `[[事件扩展点]]` | `ScriptEvents.cpp` 的事件类型表 | 新增事件类型的唯一登记位置 |
| `ScriptEventTemplate.*` | `Main/src/Script/` | 新增事件类型的模板（默认不启用） |
| `lua:` 注释 | 每个 API 函数上方 | Lua 参数/返回值标记，供文档与测试同步 |
| `ScriptApi.h` | 注册期辅助函数 | `ReadString/ReadInteger/ReadField*/ResolvePath/Authorize/PushError` |

### 8.2 新增一个函数（已有模块）

以 `jk.file` 为例，在 `ScriptApiFile.cpp` 加：

```cpp
/// lua: jk.file.size(path: string) -> integer | nil, err:string
/// 参数：path（string，必填）
/// 返回：文件字节数；失败或拒绝返回 nil, err
int FileSize(lua_State* L) {
    ScriptEngine* engine = Api::EngineOf(L);
    if (!engine) return Api::PushError(L, "脚本引擎不存在");
    std::string input;
    if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "size 的参数必须是路径");
    std::wstring path;
    std::string display, key, error;
    if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);
    if (!Api::Authorize(*engine, RiskKind::FileRead, key, "读取文件大小：" + display, &error)) {
        return Api::PushError(L, error);
    }
    const int64_t size = nbase::GetFileSize(nbase::PathString(path));
    if (size < 0) return Api::PushError(L, "文件不存在：" + display);
    lua_pushinteger(L, (lua_Integer)size);
    return 1;
}
```

然后在同文件的 `RegisterFileApi` 中：

```cpp
Api::SetFunction(L, "size", FileSize);
```

并同步本文档的 API 表。

### 8.3 新增一个 API 模块（与 Host/File/Net 并列）

1. 复制 `ScriptApiTemplate.{h,cpp}` 为 `ScriptApiXxx.{h,cpp}`，只保留一个领域；
2. 加入 `Main.vcxproj` 与 `Main.vcxproj.filters`（`src\Script` 过滤器）；
3. 在 `ScriptApi.cpp` 中包含新头文件；
4. 在 `ScriptApi.cpp` 的 `[[脚本 API 扩展点]]` 处注册：
   ```cpp
   if (!RegisterXxxApi(L, engine, error)) return false;
   ```
5. 在本文档第 4 节新增 `jk.xxx` 小节与参数标记；
6. 在测试脚本 `test.lua` 增加 `M.TestXxx`，在 `RunAll` 中调用；
7. 编译并运行 probe：
   ```powershell
   msbuild Main\Main.vcxproj /t:ClCompile /p:Configuration=Debug /p:Platform=x64
   msbuild Temp\ScriptProbe\ScriptProbe.vcxproj /p:Configuration=Release /p:Platform=x64
   Temp\ScriptProbe\bin\ScriptProbe.exe
   ```

模板中的 `jk.template.hello/sum/echo/fail/read_text` 就是五种典型形态：
无参返回、数字参数、表参数、错误返回、**高风险操作（ResolvePath + Authorize）**。

### 8.4 新增一个 Lua 可见的 C++ 类

参照 `ScriptClasses.cpp` 的 `jk.Process`：

```cpp
class MyClass { public: explicit MyClass(int64_t v); int64_t Value() const; ... };

luabridge::getGlobalNamespace(L)
    .beginNamespace("jk")
        .beginClass<MyClass>("MyClass")
            .addConstructor<void (*)(int64_t)>()
            .addFunction("value", &MyClass::Value)
        .endClass()
    .endNamespace();
```

注册放在 `RegisterScriptClasses` 中；类只应暴露无副作用或低风险的成员函数；
涉及文件/网络/远程命令的成员必须走 `ScriptGuard`。

### 8.5 新增一个事件类型

1. 复制 `ScriptEventTemplate.{h,cpp}` 为 `ScriptEventXxx.{h,cpp}`，改事件类型名与 `EmitXxxEvent`；
2. 把事件类型名追加到 `ScriptEvents.cpp` 的 `[[事件扩展点]]` 表；
3. 加入 `Main.vcxproj` 与 `Main.vcxproj.filters`；
4. 在触发方调用 `EmitXxxEvent(engine, message, args)` 或
   `ScriptRuntime::EmitEvent("新类型", message, args...)`；
5. 在本文档 4.5 节的事件类型表新增一行，并在 `test.lua` 增加
   `jk.event.register("新类型", "OnXxx")` 用例。

事件回调签名固定为 `function M.OnXxx(message, ...)`；C++ 的 `message` 与 `args...` 原样传入。
模板默认不启用：事件类型没有登记在 `ScriptEvents.cpp` 时，`Emit` 会以“未知事件类型”返回 false。

### 8.6 扩展开关与默认行为

* `ScriptApiTemplate.cpp` 参与编译，但 `ScriptApi.cpp` 中的
  `// if (!RegisterTemplateApi(L, engine, error)) return false;` 保持注释，
  因此模板不会默认出现在 `jk` 命名空间，也不会改变现有脚本行为。
* `ScriptEventTemplate.cpp` 参与编译，但事件类型没有登记在 `ScriptEvents.cpp`，
  因此 `EmitTemplateEvent` 会以“未知事件类型”失败，不会影响现有脚本。
* 启用模板仅用于验证时，取消对应注释/登记即可；发布前应恢复，或把模板改名为正式模块。

## 9. 限制与人工验证项

* 脚本只在 UI 线程执行；跨线程调用会触发重入保护或数据竞争。
* 默认不自动加载脚本；当前没有脚本管理页面。
* `jk.host` 直接改宿主状态（暂停、置顶、注入、远程命令）；真实副作用需在受控环境人工验证。
* HTTP 请求不可中断；`cancel` 只丢弃结果。
* 确认层依赖 `Main.xml` 的控件名（`ScriptConfirm*`，见 `Common/CustomDefines.h`）；
  控件缺失时文件/网络操作全部拒绝。
* “总是允许”不落盘。
* 脚本层模板与 `ScriptApi.cpp` 已通过 `Debug|x64` 的 `Build` 与 `Release|x64` 的 `ClCompile`；
  Release/Cpl_Release 的完整链接未在本次验证中重跑（`CommCtrlBoxes.lib` 已存在）。

## 10. 参考文件

| 文件 | 关注点 |
| --- | --- |
| `Main/src/Script/ScriptApi.cpp` | `jk` 命名空间、`RegisterAll`、**`[[脚本 API 扩展点]]`** |
| `Main/src/Script/ScriptApiTemplate.{h,cpp}` | 新增 API 模块模板、`lua:` 参数标记、高风险操作示例 |
| `Main/src/Script/ScriptEvents.{h,cpp}` | 事件类型表、固定入口事件（`OnEnable/OnDisable`）、`[[事件扩展点]]` |
| `Main/src/Script/ScriptEventBus.{h,cpp}` | 事件订阅、C++ 触发、回调分发 |
| `Main/src/Script/ScriptApiEvent.{h,cpp}` | `jk.event.register/unregister` |
| `Main/src/Script/ScriptEventTemplate.{h,cpp}` | 新增事件类型模板（默认不启用） |
| `Main/src/Script/ScriptSandbox.cpp` | 沙箱裁剪、受限 `load/require` |
| `Main/src/Script/ScriptGuard.{h,cpp}` | 授权键、会话缓存、`IConfirmSink` |
| `Main/src/Script/ScriptEngine.{h,cpp}` | VM 生命周期、`LoadScript`、`CallModule`、错误与重入 |
| `Main/src/Script/ScriptMetadata.{h,cpp}` | 元数据解析（`@title`/`@comment`，拼写容错、多行值） |
| `Main/src/Script/ScriptCatalog.{h,cpp}` | 顶层脚本文件枚举（插件列表数据源） |
| `Main/src/Script/ScriptConfirmOverlay.cpp` | 主窗口内模态确认层 |
| `Main/src/Script/ScriptApiNet.cpp` | 异步 HTTP、回调引用、取消 |
| `Main/resources/themes/default/MainWindow/Main.xml` | `ScriptConfirmLayer` 等确认层控件 |
| `Run/<Config>_<Platform>/scripts/test.lua` | 分项测试脚本（`RunAll`） |
| `Temp/ScriptProbe/` | 不依赖 Main 的自动验证程序 |

## 11. 脚本元数据与插件列表

### 11.1 元数据块

脚本可在文件最顶部写：

```lua
--[[
@title 标题
@comment 简介
--]]
```

* 解析器：`ScriptMetadata::ParseScriptMetadata`（纯函数，UTF-8 源码；只认文件开头、跳过 BOM/空白后的第一个
  `--[[ ... --]]` 块）。
* `@title` 标题；`@comment` 简介。字段名大小写不敏感；`@comment` 容忍常见拼写错误：
  `@coment`、`@commet`、`@comments`、`@commnet`、`@commment`、`@commentt`。
* 值可写在字段同一行，也可续写在后续行（直到下一个 `@` 字段或 `--]]`），多行以空格连接。
* 标题缺失时列表显示“未命名脚本”；简介缺失时内容标签显示文件名（含 `.lua`）。有元数据时按元数据原样显示。
* `ReadScriptMetadata` 只读取文件前 16KB，避免为刷新列表读整份脚本。

### 11.2 插件列表（MainWindow）

* 数据源：`ScriptCatalog::ListScriptFiles(scriptRoot)` 只列顶层 `*.lua`，按文件名排序；`lib/` 等子目录中的
  模块（例如 `lib/helper.lua`）不会出现在列表里，脚本里用 `require("lib.helper")` 加载。
* 列表项：`CustomSwitch`，`DataID = "PluginListItem"`；标题/内容标签分别显示元数据标题/简介。
* 回调：每个项的 `SetEvent` 绑定 `MainWindow::HandleSettingItemClick_ScriptList`；开关打开调用
  `ScriptRuntime::EnableScript(file)`（触发 `OnEnable`），关闭调用 `DisableScript(file)`（触发 `OnDisable`）；
  失败时以引擎实际状态回写开关并弹出错误框。
* 实时更新：`MainWindow` 在 `InitWindow` 启动 1 秒 `WM_TIMER`（id `0x5343`）调用 `RefreshScriptList`；
  只在插件列表页可见时扫描。按文件名对比新增/删除、按 `FILETIME/大小` 判断是否重读元数据并更新标签；
  已启用的脚本文件被删除时先执行 `DisableScript` 再移除列表项。
* 防重入：`ScriptListRefreshing`、`ScriptOperationInProgress` 与 `ConfirmOverlay->IsConfirming()` 共同阻止
  刷新与启停操作嵌套。
* 开关状态以 `ScriptRuntime::IsScriptEnabled(file)` 为准，可反映外部 C++ 启用/禁用后的状态。
* 搜索：`EDIT_SEARCHPLUGINBOX`（RichEdit）的 `AttachTextChange` 进入 `MainWindow::HandleSettingItemClick(EventArgs*)`，
  更新 `SearchPlugin`（转小写）并重置 250ms 防抖 `WM_TIMER`（id `0x5345`）；防抖结束调用 `RefreshScriptList`，
  按标题、简介、文件名匹配（不区分大小写）。不匹配的项只 `SetVisible(false)`，仍保留在列表/索引中，
  因此不会因为搜索而被禁用；清空搜索后恢复显示。
* 进程搜索：`_SearchProcessBox` 文本变化更新 `SearchProc` 并重置 250ms 防抖 `WM_TIMER`（id `0x5344`），
  防抖结束后调用 `ThreadFetchProcess->trigger()` 唤醒抓取线程立即 `FetchProcess`（`ThreadTimer` 新增通用
  `trigger()`，见 `Core/utils/ThreadTimer.h`）。
* 插件页打开时（`HandleSettingItemClick` 的 `_PluginListBtn` 分支）立即刷新一次，不等待下一个定时周期。
* 文件内容变化只刷新标题/简介标签，不自动重载已启用脚本；关闭再打开开关（或重新 `DisableScript`/`EnableScript`）
  才会执行新代码。
