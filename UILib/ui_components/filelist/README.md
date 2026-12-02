# filelist 模块（IExplorerBrowser 文件列表框）

基于 Shell `IExplorerBrowser` 的文件列表框，按职责分两层：

```
file_list_browser.{h,cpp}   FileListBrowser / FileListObserver：COM 层封装，
                            不依赖 duilib，负责创建、导航、视图配置、选中项查询
file_list_box.{h,cpp}       FileListBox：duilib 控件，只负责把浏览器绑定到
                            控件生命周期（窗口句柄、位置、可见性、禁用、销毁时机）
```

## 前置条件

- 调用线程必须已经以 STA 初始化 COM
  （`CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)`）；主程序在 `Main/src/Entry.cpp` 已初始化。
- 宿主窗口不能是分层窗口（`WS_EX_LAYERED`），与有窗 CEF 控件相同。
- 控件只用于固定布局容器，不要放进可滚动容器：原生子窗口不参与 duilib 的裁剪与滚动。
- 控件创建时会自动给宿主窗口追加 `WS_CLIPSIBLINGS | WS_CLIPCHILDREN`，否则父窗口重绘会盖住浏览器视图。

## 生命周期（重要）

- 控件在 `DoInit()`（即 duilib `AttachDialog` 期间）创建 `IExplorerBrowser`；XML 属性在此之前已经写入。
- 宿主窗口收到 `WM_DESTROY` 时，控件通过 `ui::IUIMessageFilter` 抢在子窗口消失之前调用
  `IExplorerBrowser::Destroy()`。实测：宿主窗口销毁后再调用 `Destroy()` 会阻塞消息循环
  （`EBO_SHOWFRAMES` 下必现），因此不能把它留到控件析构里。
- 如果宿主窗口在消息过滤器之外被销毁（例如非 duilib 路径直接 `DestroyWindow`），
  `FileListBrowser::Destroy()` 会检测宿主失效并退化为 `Unadvise + Release`，同样不会阻塞。
- 控件重新挂到另一个宿主窗口（再次 `AttachDialog`）时会销毁并重建浏览器，并回到原目录。

## 用法

### XML

```xml
<FileListBox name="files" folder="D:\logs" viewmode="details"
             flags="showselalways,fullrowselect" options="noborder"/>
```

控件需要在窗口的 `CreateControl` 回调里注册，按 `L"FileListBox"` 返回 `new nim_comp::FileListBox`：

```cpp
ui::Control* MainWindow::CreateControl(const std::wstring& class_name) {
  if (class_name == L"FileListBox") return new nim_comp::FileListBox;
  return nullptr;
}
```

### 代码

```cpp
auto* files = new nim_comp::FileListBox;
files->SetFixedWidth(600);
files->SetFixedHeight(400);
files->SetAttribute(L"folder", L"D:\\logs");     // 创建前调用会被记录，创建后自动导航
files->SetAttribute(L"viewmode", L"details");

files->GetBrowser().SetObserver(&observer);       // 导航事件观察者
files->GetBrowser().NavigateToPath(L"D:\\other"); // 同上，可随时调用
files->GetBrowser().Refresh();

std::vector<std::wstring> selected = files->GetBrowser().GetSelectedPaths();
```

## XML 属性

| 属性 | 说明 |
| --- | --- |
| `folder` / `path` | 初始目录，支持 `SHCreateItemFromParsingName` 能解析的路径（文件系统、`shell:` 等）。创建前设置会记录并在创建后导航 |
| `viewmode` | `icon` / `smallicon` / `list` / `details` / `thumbnail` / `tile` / `content` / `auto`（也接受 `fvm_` 前缀与数值） |
| `flags` | `FWF_*` 名称（前缀可省略）组合，用空格、逗号、分号或竖线分隔；也接受数值 |
| `options` | `EBO_*` 名称（前缀可省略）组合，写法同 `flags`；只在创建时生效 |

## FileListBrowser 接口

| 分类 | 接口 |
| --- | --- |
| 创建/宿主 | `Create`、`Destroy`、`IsCreated`、`GetHostWindow`、`GetBrowserWindow` |
| 布局/可见 | `SetRect`、`Show`、`SetEnabled` |
| 视图 | `SetOptions`/`GetOptions`、`SetViewMode`/`GetViewMode`、`SetFolderFlags`/`GetFolderFlags` |
| 导航 | `NavigateToPath`、`NavigateToIDList`、`NavigateToItem`、`GetCurrentPath` |
| 选中 | `GetSelection`、`GetSelectedPaths`、`GetSelectedPath`、`SelectItem` |
| 其他 | `GetItemCount`、`Refresh`、`SetObserver`、`PidlToPath` |

约定：

- `GetSelection` 在没有选中项时返回 `S_OK` 且 `*items == nullptr`
  （底层 `IFolderView::Items(SVGIO_SELECTION)` 的空结果 `ERROR_NOT_FOUND` 已归一化）。
- `GetCurrentPath` / 事件里的路径都是 `SIGDN_DESKTOPABSOLUTEPARSING` 形式的规范化路径。
- 所有接口必须在宿主窗口所属的 UI 线程（STA）上调用。

## 已验证行为（Windows 10 22H2 / 19045，SDK 10.0.22621）

底层探针与 duilib 集成测试覆盖：

- `Initialize` 会同步创建宿主窗口的直系子窗口 `ExplorerBrowserControl`；通过「创建前后直系子窗口差集」
  识别浏览器窗口，不依赖 shell 内部窗口类名，视图创建后再用 `IShellView::GetWindow()` 向上回溯校正。
- `EBO_NONE` 时视图直接铺满浏览器窗口；`EBO_SHOWFRAMES` 会额外生成导航窗格。控件默认 `EBO_NONE`。
- 隐藏/显示、`EnableWindow`、运行期 `SetRect`（含 0×0 与恢复）、运行期 `SetFolderSettings` 切换视图模式、
  `IShellView::Refresh`、`IFolderView::SelectItem`、`IFolderView::Items(SVGIO_SELECTION|ALLVIEW)`、
  `IFolderView::ItemCount` 均可用；空目录/空选中的 `ERROR_NOT_FOUND` 已按上文归一化。
- 宿主窗口尚未 `ShowWindow` 时初始导航也能完成；窗口尺寸变化后浏览器窗口与控件位置、大小一致。
- 宿主窗口 `WM_DESTROY` 内销毁浏览器后，窗口关闭不阻塞。

## 已知限制

- **没有选中项变化事件**：`IExplorerBrowser` 只提供导航事件；`IShellView` 不实现
  `IConnectionPointContainer`（实测 `E_NOINTERFACE`），因此不提供 `AttachSelectionChange`。
  请在需要时调用 `GetSelection` / `GetSelectedPaths`。
- 原生子窗口不参与 duilib 裁剪，控件不能放进可滚动容器。
- 重新挂载到另一个宿主窗口会重建浏览器，只恢复目录，不保证保留选中项与滚动位置。
- 每个控件创建独立的 `IExplorerBrowser`，未使用 property bag 持久化视图状态。

## 构建

- 源文件已加入 `UILib/ui_components/ui_components.vcxproj`（Debug/Release、Win32/x64）与 `CMakeLists.txt`。
- 最终 EXE 需要链接 `Shell32.lib`、`Ole32.lib`（`Main.vcxproj` 已包含）。
