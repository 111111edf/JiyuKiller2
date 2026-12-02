/**
 * @file file_list_browser.h
 * @brief IExplorerBrowser 的底层封装：负责浏览器对象的创建、导航、视图配置与选中项查询。
 *
 * 本文件不依赖 duilib，只依赖 Windows Shell COM 接口；需要在已初始化 COM（STA）的 UI
 * 线程上使用。文件列表框控件（file_list_box.h）在此之上封装控件生命周期。
 */
#pragma once

#include <ShObjIdl.h>
#include <ShlObj.h>

#include <string>
#include <vector>

namespace nim_comp {

/**
 * @brief FileListBrowser 的事件观察者。
 *
 * 所有回调都在调用 Create/Destroy/Navigate 的线程（即宿主窗口的 UI 线程）上同步触发，
 * 对象生命周期由调用者负责，必须在 FileListBrowser 销毁前保持有效。
 *
 * 说明：IExplorerBrowser 只提供导航相关的事件，不提供选中项变化事件
 * （IShellView 不实现 IConnectionPointContainer，已实测返回 E_NOINTERFACE），
 * 因此选中项需要通过 GetSelection/GetSelectedPaths 主动查询。
 */
class FileListObserver {
 public:
  virtual ~FileListObserver() = default;

  /**
   * @brief 导航开始
   * @param[in] path 目标路径（SIGDN_DESKTOPABSOLUTEPARSING 形式），可能为空
   */
  virtual void OnFileListNavigationPending(const std::wstring& /*path*/) {}

  /**
   * @brief 视图创建完成
   * @param[in] view 当前 IShellView，仅在回调期间有效，不得保存
   */
  virtual void OnFileListViewCreated(IShellView* /*view*/) {}

  /**
   * @brief 导航完成
   * @param[in] path 规范化后的当前路径，可能为空（非文件系统项时取不到路径）
   */
  virtual void OnFileListNavigationComplete(const std::wstring& /*path*/) {}

  /**
   * @brief 导航失败
   * @param[in] path 目标路径，可能为空
   */
  virtual void OnFileListNavigationFailed(const std::wstring& /*path*/) {}
};

/**
 * @brief IExplorerBrowser 封装。
 *
 * 生命周期：
 * - Create 只能在宿主窗口有效时调用，且同一个实例只能成功创建一次；
 * - Destroy 必须尽可能在宿主窗口销毁之前调用。IExplorerBrowser::Destroy 依赖宿主
 *   窗口，在宿主窗口已经销毁后调用会阻塞消息循环（已实测）；本类在宿主窗口已失效时
 *   会自动退化为「解除事件绑定 + 释放接口」，不会调用 Destroy。
 *
 * 线程：所有方法都必须在宿主窗口所属的 UI 线程、且该线程已以 STA 初始化 COM 时调用。
 */
class FileListBrowser {
 public:
  FileListBrowser();
  ~FileListBrowser();

  FileListBrowser(const FileListBrowser&) = delete;
  FileListBrowser& operator=(const FileListBrowser&) = delete;

  /**
   * @brief 创建浏览器并挂到宿主窗口上
   * @param[in] host_window 宿主窗口（浏览器窗口会成为它的子窗口）
   * @param[in] rect 浏览器初始位置，相对宿主窗口客户区
   * @return 成功返回 true
   */
  bool Create(HWND host_window, const RECT& rect);

  /**
   * @brief 销毁浏览器对象。可重复调用。
   */
  void Destroy();

  /**
   * @brief 是否已创建
   */
  bool IsCreated() const { return browser_ != nullptr; }

  /**
   * @brief 获取宿主窗口
   */
  HWND GetHostWindow() const { return host_; }

  /**
   * @brief 获取浏览器自身的窗口（IExplorerBrowser 在宿主窗口下创建的直系子窗口），
   *        用于显示、隐藏与禁用。视图尚未创建时可能为 nullptr。
   */
  HWND GetBrowserWindow() const { return browser_window_; }

  /**
   * @brief 设置浏览器位置，相对宿主窗口客户区
   */
  void SetRect(const RECT& rect);

  /**
   * @brief 显示/隐藏浏览器窗口。视图窗口尚未创建时会记录状态，创建后自动应用。
   */
  void Show(bool show);

  /**
   * @brief 启用/禁用浏览器窗口（含其内部视图）。浏览器窗口尚未创建时会记录状态，
   *        创建后自动应用。
   */
  void SetEnabled(bool enabled);

  /**
   * @brief 设置观察者，传 nullptr 取消
   */
  void SetObserver(FileListObserver* observer) { observer_ = observer; }

  /**
   * @brief 设置 IExplorerBrowser 选项（EBO_*）。只在 Create 时生效，创建后调用仅记录，
   *        重新创建后生效。
   */
  void SetOptions(EXPLORER_BROWSER_OPTIONS options);

  /**
   * @brief 获取配置的 IExplorerBrowser 选项
   */
  EXPLORER_BROWSER_OPTIONS GetOptions() const { return options_; }

  /**
   * @brief 设置视图模式（FVM_*）。创建前调用则作为初始模式，创建后立即应用。
   */
  void SetViewMode(FOLDERVIEWMODE view_mode);

  /**
   * @brief 获取配置的视图模式
   */
  FOLDERVIEWMODE GetViewMode() const { return view_mode_; }

  /**
   * @brief 设置文件夹标志（FWF_*）。创建前调用则作为初始标志，创建后立即应用。
   */
  void SetFolderFlags(FOLDERFLAGS flags);

  /**
   * @brief 获取配置的文件夹标志
   */
  FOLDERFLAGS GetFolderFlags() const { return folder_flags_; }

  /**
   * @brief 导航到路径。创建前调用会被记录，创建完成后自动导航，因此可直接用于 XML 初始目录。
   * @param[in] path 支持 SHCreateItemFromParsingName 解析的路径（文件系统路径、shell: 等）
   * @return 已创建时返回导航是否提交成功；未创建时返回 true 表示已记录
   */
  bool NavigateToPath(const std::wstring& path);

  /**
   * @brief 通过 PIDL 导航
   */
  bool NavigateToIDList(PCIDLIST_ABSOLUTE pidl);

  /**
   * @brief 通过 IShellItem 导航
   */
  bool NavigateToItem(IShellItem* item);

  /**
   * @brief 获取最后一次导航完成的规范化路径；尚未完成导航时为空
   */
  std::wstring GetCurrentPath() const { return current_path_; }

  /**
   * @brief 查询当前选中项
   * @param[out] items 选中项数组，调用者负责 Release；没有选中项时返回 S_OK 且 *items 为 nullptr
   * @return 标准 HRESULT
   */
  HRESULT GetSelection(IShellItemArray** items) const;

  /**
   * @brief 获取所有选中项的路径（SIGDN_DESKTOPABSOLUTEPARSING 形式）
   */
  std::vector<std::wstring> GetSelectedPaths() const;

  /**
   * @brief 获取第一个选中项的路径，没有选中项时返回空串
   */
  std::wstring GetSelectedPath() const;

  /**
   * @brief 获取指定视图的项数量
   * @param[in] view SVGIO_ALLVIEW / SVGIO_SELECTION 等
   */
  int GetItemCount(SVGIO view = SVGIO_ALLVIEW) const;

  /**
   * @brief 选中指定索引的项
   * @param[in] index 项索引，-1 表示清除选择
   * @param[in] flags SVSI_* 组合
   */
  HRESULT SelectItem(int index, SVSIF flags = SVSI_SELECT | SVSI_DESELECTOTHERS);

  /**
   * @brief 刷新当前视图
   */
  HRESULT Refresh() const;

  /**
   * @brief 将 PIDL 转换为 SIGDN_DESKTOPABSOLUTEPARSING 形式的路径
   */
  static std::wstring PidlToPath(PCIDLIST_ABSOLUTE pidl);

 private:
  class EventSink;

  /**
   * @brief 当前视图，已 AddRef，调用者负责 Release
   */
  IShellView* GetShellView() const;

  /**
   * @brief 当前 IFolderView，已 AddRef，调用者负责 Release
   */
  IFolderView* GetFolderView() const;

  /**
   * @brief 从当前视图反推浏览器窗口
   */
  void UpdateBrowserWindow();

  /**
   * @brief 把记录的显示/禁用状态应用到浏览器窗口
   */
  void ApplyWindowState();

  /**
   * @brief 应用视图模式与文件夹标志
   */
  void ApplyFolderSettings();

  /**
   * @brief 创建完成后执行被记录的导航
   */
  void NavigatePendingPath();

  // 事件回调（由 EventSink 调用）
  void NotifyNavigationPending(PCIDLIST_ABSOLUTE pidl);
  void NotifyViewCreated(IShellView* view);
  void NotifyNavigationComplete(PCIDLIST_ABSOLUTE pidl);
  void NotifyNavigationFailed(PCIDLIST_ABSOLUTE pidl);

  IExplorerBrowser* browser_ = nullptr;
  EventSink* sink_ = nullptr;
  DWORD advise_cookie_ = 0;
  HWND host_ = nullptr;
  HWND browser_window_ = nullptr;
  FileListObserver* observer_ = nullptr;
  FOLDERVIEWMODE view_mode_ = FVM_DETAILS;
  FOLDERFLAGS folder_flags_ = FWF_SHOWSELALWAYS;
  EXPLORER_BROWSER_OPTIONS options_ = EBO_NONE;
  bool visible_ = true;
  bool enabled_ = true;
  std::wstring pending_path_;
  std::wstring current_path_;
};

}  // namespace nim_comp
