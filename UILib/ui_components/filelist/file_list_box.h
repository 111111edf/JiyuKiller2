/**
 * @file file_list_box.h
 * @brief 基于 IExplorerBrowser 的文件列表框控件。
 *
 * 控件只负责把 FileListBrowser 绑定到 duilib 控件生命周期（窗口句柄、位置、可见性、
 * 禁用状态、宿主窗口销毁时机）；导航、视图配置、选中项查询等能力全部由
 * FileListBrowser 提供，通过 GetBrowser() 访问，避免在控件层重复实现。
 */
#pragma once

#include "file_list_browser.h"

#include <string>

namespace nim_comp {

/**
 * @brief 文件列表框控件。
 *
 * XML 属性：
 * - folder / path：初始目录，支持文件系统路径与 shell: 形式
 * - viewmode：icon / smallicon / list / details / thumbnail / tile / content / auto
 * - flags：FWF_* 名称（可省略前缀）的组合，用空格、逗号、分号或 | 分隔；也可写数值
 * - options：EBO_* 名称（可省略前缀）的组合，写法同 flags；也可写数值
 *
 * 约束（与有窗 CEF 控件相同）：宿主窗口不能是分层窗口（WS_EX_LAYERED），
 * 并且控件应放在固定布局的容器中，不要放进可滚动容器。
 */
class FileListBox : public ui::Control, public ui::IUIMessageFilter {
 public:
  FileListBox();
  ~FileListBox() override;

  FileListBox(const FileListBox&) = delete;
  FileListBox& operator=(const FileListBox&) = delete;

  // ui::Control
  std::wstring GetType() const override;
  void DoInit() override;
  void SetWindow(ui::Window* pManager, ui::Box* pParent, bool bInit) override;
  void SetPos(ui::UiRect rc) override;
  void SetVisible_(bool bVisible) override;
  void SetInternVisible(bool bVisible) override;
  void SetEnabled(bool bEnable) override;
  void SetAttribute(const std::wstring& strName, const std::wstring& strValue) override;

  // ui::IUIMessageFilter：在宿主窗口 WM_DESTROY 时抢在子窗口消失前销毁浏览器
  LRESULT MessageHandler(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled) override;

  /**
   * @brief 获取底层浏览器对象。导航、视图配置、选中项查询等接口都在这里。
   */
  FileListBrowser& GetBrowser() { return browser_; }
  const FileListBrowser& GetBrowser() const { return browser_; }

  /**
   * @brief 浏览器是否已创建成功（COM 未初始化、宿主窗口无效等情况下会返回 false）
   */
  bool IsBrowserCreated() const { return browser_.IsCreated(); }

 private:
  void CreateBrowser();
  void DestroyBrowser();
  void ApplyPos();
  void ApplyVisible();
  void RegisterHostWindow();
  void UnregisterHostWindow();

  static bool ParseViewMode(const std::wstring& text, FOLDERVIEWMODE* view_mode);
  static bool ParseFolderFlags(const std::wstring& text, FOLDERFLAGS* flags);
  static bool ParseBrowserOptions(const std::wstring& text, EXPLORER_BROWSER_OPTIONS* options);

  FileListBrowser browser_;

  // 注册了消息过滤器的宿主窗口，用于在控件销毁时反注册
  ui::Window* filter_window_ = nullptr;

  // 最近一次下发给浏览器的位置，避免重复 SetRect
  RECT applied_rect_ = {};
};

}  // namespace nim_comp
