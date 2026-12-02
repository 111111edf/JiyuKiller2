#include "stdafx.h"

#include "file_list_browser.h"

#include <new>

namespace nim_comp {

namespace {

struct DirectChildContext {
  HWND parent = nullptr;
  std::vector<HWND>* children = nullptr;
};

BOOL CALLBACK CollectDirectChild(HWND child, LPARAM param) {
  auto* context = reinterpret_cast<DirectChildContext*>(param);
  if (::GetParent(child) == context->parent) context->children->push_back(child);
  return TRUE;
}

/**
 * @brief 枚举宿主窗口的直系子窗口
 */
std::vector<HWND> GetDirectChildren(HWND parent) {
  std::vector<HWND> children;
  if (!parent || !::IsWindow(parent)) return children;

  DirectChildContext context;
  context.parent = parent;
  context.children = &children;
  ::EnumChildWindows(parent, CollectDirectChild, reinterpret_cast<LPARAM>(&context));
  return children;
}

}  // namespace

/**
 * @brief IExplorerBrowserEvents 的实现，把浏览器事件转发给 FileListBrowser。
 *
 * 只持有 FileListBrowser 的裸指针：FileListBrowser 在销毁前一定先 Unadvise，
 * 因此不会出现反向引用造成的循环引用。
 */
class FileListBrowser::EventSink : public IExplorerBrowserEvents {
 public:
  explicit EventSink(FileListBrowser* owner) : owner_(owner) {}

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv_object) override {
    if (!ppv_object) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IExplorerBrowserEvents) {
      *ppv_object = static_cast<IExplorerBrowserEvents*>(this);
      AddRef();
      return S_OK;
    }
    *ppv_object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override { return ::InterlockedIncrement(&reference_count_); }

  ULONG STDMETHODCALLTYPE Release() override {
    const LONG count = ::InterlockedDecrement(&reference_count_);
    if (count == 0) delete this;
    return count;
  }

  // IExplorerBrowserEvents
  HRESULT STDMETHODCALLTYPE OnNavigationPending(PCIDLIST_ABSOLUTE pidl) override {
    if (owner_) owner_->NotifyNavigationPending(pidl);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnViewCreated(IShellView* view) override {
    if (owner_) owner_->NotifyViewCreated(view);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnNavigationComplete(PCIDLIST_ABSOLUTE pidl) override {
    if (owner_) owner_->NotifyNavigationComplete(pidl);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnNavigationFailed(PCIDLIST_ABSOLUTE pidl) override {
    if (owner_) owner_->NotifyNavigationFailed(pidl);
    return S_OK;
  }

 private:
  ~EventSink() = default;

  FileListBrowser* owner_ = nullptr;
  LONG reference_count_ = 1;
};

FileListBrowser::FileListBrowser() = default;

FileListBrowser::~FileListBrowser() {
  Destroy();
}

bool FileListBrowser::Create(HWND host_window, const RECT& rect) {
  if (browser_) return false;
  if (!host_window || !::IsWindow(host_window)) return false;

  IExplorerBrowser* browser = nullptr;
  HRESULT hr = ::CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IExplorerBrowser, reinterpret_cast<void**>(&browser));
  if (FAILED(hr) || !browser) return false;

  hr = browser->SetOptions(options_);
  if (FAILED(hr)) {
    browser->Release();
    return false;
  }

  EventSink* sink = new (std::nothrow) EventSink(this);
  if (!sink) {
    browser->Release();
    return false;
  }

  DWORD advise_cookie = 0;
  hr = browser->Advise(sink, &advise_cookie);
  if (FAILED(hr)) {
    sink->Release();
    browser->Release();
    return false;
  }

  // Initialize 会同步创建浏览器窗口（宿主窗口的直系子窗口），用前后差集把它识别出来，
  // 之后才能在不依赖 shell 内部窗口类名的前提下显示/隐藏浏览器。
  const std::vector<HWND> children_before = GetDirectChildren(host_window);

  FOLDERSETTINGS folder_settings = {};
  folder_settings.ViewMode = view_mode_;
  folder_settings.fFlags = folder_flags_;
  hr = browser->Initialize(host_window, &rect, &folder_settings);
  if (FAILED(hr)) {
    browser->Unadvise(advise_cookie);
    sink->Release();
    browser->Release();
    return false;
  }

  browser_ = browser;
  sink_ = sink;
  advise_cookie_ = advise_cookie;
  host_ = host_window;

  const std::vector<HWND> children_after = GetDirectChildren(host_window);
  for (HWND child : children_after) {
    bool existed = false;
    for (HWND old_child : children_before) {
      if (old_child == child) {
        existed = true;
        break;
      }
    }
    if (!existed) {
      browser_window_ = child;
      break;
    }
  }

  browser_->SetRect(nullptr, rect);
  ApplyWindowState();
  NavigatePendingPath();
  return true;
}

void FileListBrowser::Destroy() {
  if (browser_) {
    if (advise_cookie_) {
      browser_->Unadvise(advise_cookie_);
      advise_cookie_ = 0;
    }
    // IExplorerBrowser::Destroy 依赖宿主窗口；宿主窗口销毁后再调用会阻塞消息循环
    // （已实测），此时只释放引用。
    if (host_ && ::IsWindow(host_)) {
      browser_->Destroy();
    }
    browser_->Release();
    browser_ = nullptr;
  }

  // Unadvise 之后浏览器不再持有 sink，释放本类持有的引用即可；
  // 若 Unadvise 失败，浏览器在 Release 时也会释放它持有的引用。
  if (sink_) {
    sink_->Release();
    sink_ = nullptr;
  }

  advise_cookie_ = 0;
  host_ = nullptr;
  browser_window_ = nullptr;
}

void FileListBrowser::SetRect(const RECT& rect) {
  if (browser_) browser_->SetRect(nullptr, rect);
}

void FileListBrowser::Show(bool show) {
  visible_ = show;
  ApplyWindowState();
}

void FileListBrowser::SetEnabled(bool enabled) {
  enabled_ = enabled;
  ApplyWindowState();
}

void FileListBrowser::ApplyWindowState() {
  if (!browser_window_ || !::IsWindow(browser_window_)) UpdateBrowserWindow();
  if (!browser_window_ || !::IsWindow(browser_window_)) return;

  ::ShowWindow(browser_window_, visible_ ? SW_SHOW : SW_HIDE);
  ::EnableWindow(browser_window_, enabled_ ? TRUE : FALSE);
}

void FileListBrowser::SetOptions(EXPLORER_BROWSER_OPTIONS options) {
  options_ = options;
}

void FileListBrowser::SetViewMode(FOLDERVIEWMODE view_mode) {
  if (view_mode_ == view_mode) return;
  view_mode_ = view_mode;
  ApplyFolderSettings();
}

void FileListBrowser::SetFolderFlags(FOLDERFLAGS flags) {
  if (folder_flags_ == flags) return;
  folder_flags_ = flags;
  ApplyFolderSettings();
}

void FileListBrowser::ApplyFolderSettings() {
  if (!browser_) return;

  FOLDERSETTINGS folder_settings = {};
  folder_settings.ViewMode = view_mode_;
  folder_settings.fFlags = folder_flags_;
  browser_->SetFolderSettings(&folder_settings);
}

bool FileListBrowser::NavigateToPath(const std::wstring& path) {
  if (path.empty()) return false;
  if (!browser_) {
    pending_path_ = path;
    return true;
  }

  IShellItem* item = nullptr;
  const HRESULT hr = ::SHCreateItemFromParsingName(path.c_str(), nullptr, IID_IShellItem,
                                                   reinterpret_cast<void**>(&item));
  if (FAILED(hr) || !item) return false;

  const HRESULT browse_hr = browser_->BrowseToObject(item, 0);
  item->Release();
  return SUCCEEDED(browse_hr);
}

bool FileListBrowser::NavigateToIDList(PCIDLIST_ABSOLUTE pidl) {
  if (!pidl || !browser_) return false;
  return SUCCEEDED(browser_->BrowseToIDList(pidl, SBSP_ABSOLUTE));
}

bool FileListBrowser::NavigateToItem(IShellItem* item) {
  if (!item || !browser_) return false;
  return SUCCEEDED(browser_->BrowseToObject(item, 0));
}

void FileListBrowser::NavigatePendingPath() {
  if (!browser_ || pending_path_.empty()) return;

  const std::wstring path = pending_path_;
  pending_path_.clear();
  if (!NavigateToPath(path)) {
    // 保留路径，下次 Create 时重试；本次失败不额外上报（shell 未收到导航请求）。
    pending_path_ = path;
  }
}

IShellView* FileListBrowser::GetShellView() const {
  if (!browser_) return nullptr;

  IShellView* view = nullptr;
  const HRESULT hr = browser_->GetCurrentView(IID_IShellView, reinterpret_cast<void**>(&view));
  if (FAILED(hr)) return nullptr;
  return view;
}

IFolderView* FileListBrowser::GetFolderView() const {
  IShellView* shell_view = GetShellView();
  if (!shell_view) return nullptr;

  IFolderView* folder_view = nullptr;
  const HRESULT hr =
      shell_view->QueryInterface(IID_IFolderView, reinterpret_cast<void**>(&folder_view));
  shell_view->Release();
  if (FAILED(hr)) return nullptr;
  return folder_view;
}

HRESULT FileListBrowser::GetSelection(IShellItemArray** items) const {
  if (!items) return E_POINTER;
  *items = nullptr;

  IFolderView* folder_view = GetFolderView();
  if (!folder_view) return E_NOINTERFACE;

  HRESULT hr = folder_view->Items(SVGIO_SELECTION, IID_IShellItemArray,
                                  reinterpret_cast<void**>(items));
  folder_view->Release();

  // 空选择时 Items 返回 HRESULT_FROM_WIN32(ERROR_NOT_FOUND)，归一化为「无选中项」。
  if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
    *items = nullptr;
    return S_OK;
  }
  return hr;
}

std::vector<std::wstring> FileListBrowser::GetSelectedPaths() const {
  std::vector<std::wstring> paths;

  IShellItemArray* items = nullptr;
  if (FAILED(GetSelection(&items)) || !items) return paths;

  DWORD count = 0;
  if (SUCCEEDED(items->GetCount(&count))) {
    for (DWORD index = 0; index < count; ++index) {
      IShellItem* item = nullptr;
      if (FAILED(items->GetItemAt(index, &item)) || !item) continue;

      PWSTR name = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &name)) && name) {
        paths.emplace_back(name);
        ::CoTaskMemFree(name);
      }
      item->Release();
    }
  }

  items->Release();
  return paths;
}

std::wstring FileListBrowser::GetSelectedPath() const {
  const std::vector<std::wstring> paths = GetSelectedPaths();
  return paths.empty() ? std::wstring() : paths.front();
}

int FileListBrowser::GetItemCount(SVGIO view) const {
  IFolderView* folder_view = GetFolderView();
  if (!folder_view) return 0;

  int count = 0;
  const HRESULT hr = folder_view->ItemCount(static_cast<UINT>(view), &count);
  folder_view->Release();
  return SUCCEEDED(hr) ? count : 0;
}

HRESULT FileListBrowser::SelectItem(int index, SVSIF flags) {
  IFolderView* folder_view = GetFolderView();
  if (!folder_view) return E_NOINTERFACE;

  const HRESULT hr = folder_view->SelectItem(index, flags);
  folder_view->Release();
  return hr;
}

HRESULT FileListBrowser::Refresh() const {
  IShellView* view = GetShellView();
  if (!view) return E_NOINTERFACE;

  const HRESULT hr = view->Refresh();
  view->Release();
  return hr;
}

std::wstring FileListBrowser::PidlToPath(PCIDLIST_ABSOLUTE pidl) {
  if (!pidl) return std::wstring();

  PWSTR name = nullptr;
  if (SUCCEEDED(::SHGetNameFromIDList(pidl, SIGDN_DESKTOPABSOLUTEPARSING, &name)) && name) {
    std::wstring path(name);
    ::CoTaskMemFree(name);
    return path;
  }
  return std::wstring();
}

void FileListBrowser::UpdateBrowserWindow() {
  if (!host_) return;

  IShellView* view = GetShellView();
  if (!view) return;

  HWND view_window = nullptr;
  view->GetWindow(&view_window);
  view->Release();
  if (!view_window) return;

  HWND window = view_window;
  while (HWND parent = ::GetParent(window)) {
    if (parent == host_) {
      browser_window_ = window;
      return;
    }
    window = parent;
  }
}

void FileListBrowser::NotifyNavigationPending(PCIDLIST_ABSOLUTE pidl) {
  const std::wstring path = PidlToPath(pidl);
  if (observer_) observer_->OnFileListNavigationPending(path);
}

void FileListBrowser::NotifyViewCreated(IShellView* view) {
  // 视图可能在 OnViewCreated 阶段还没创建窗口，此时保留 Initialize 阶段识别出的窗口。
  UpdateBrowserWindow();
  ApplyWindowState();
  if (observer_) observer_->OnFileListViewCreated(view);
}

void FileListBrowser::NotifyNavigationComplete(PCIDLIST_ABSOLUTE pidl) {
  current_path_ = PidlToPath(pidl);
  UpdateBrowserWindow();
  ApplyWindowState();
  if (observer_) observer_->OnFileListNavigationComplete(current_path_);
}

void FileListBrowser::NotifyNavigationFailed(PCIDLIST_ABSOLUTE pidl) {
  const std::wstring path = PidlToPath(pidl);
  if (observer_) observer_->OnFileListNavigationFailed(path);
}

}  // namespace nim_comp
