#include "stdafx.h"

#include "file_list_box.h"

#include <cstdlib>
#include <cwchar>
#include <vector>

namespace nim_comp {

namespace {

struct ViewModeName {
  const wchar_t* name;
  FOLDERVIEWMODE value;
};

const ViewModeName kViewModeNames[] = {
    {L"auto", FVM_AUTO},           {L"icon", FVM_ICON},
    {L"icons", FVM_ICON},          {L"smallicon", FVM_SMALLICON},
    {L"smallicons", FVM_SMALLICON}, {L"list", FVM_LIST},
    {L"details", FVM_DETAILS},     {L"thumbnail", FVM_THUMBNAIL},
    {L"thumbnails", FVM_THUMBNAIL}, {L"tile", FVM_TILE},
    {L"tiles", FVM_TILE},          {L"thumbstrip", FVM_THUMBSTRIP},
    {L"content", FVM_CONTENT},
};

struct FlagName {
  const wchar_t* name;
  FOLDERFLAGS value;
};

const FlagName kFolderFlagNames[] = {
    {L"none", FWF_NONE},
    {L"autoarrange", FWF_AUTOARRANGE},
    {L"abbreviatednames", FWF_ABBREVIATEDNAMES},
    {L"snaptogrid", FWF_SNAPTOGRID},
    {L"ownerdata", FWF_OWNERDATA},
    {L"bestfitwindow", FWF_BESTFITWINDOW},
    {L"desktop", FWF_DESKTOP},
    {L"singlesel", FWF_SINGLESEL},
    {L"nosubfolders", FWF_NOSUBFOLDERS},
    {L"transparent", FWF_TRANSPARENT},
    {L"noclientededge", FWF_NOCLIENTEDGE},
    {L"noscroll", FWF_NOSCROLL},
    {L"alignleft", FWF_ALIGNLEFT},
    {L"noicons", FWF_NOICONS},
    {L"showselalways", FWF_SHOWSELALWAYS},
    {L"novisible", FWF_NOVISIBLE},
    {L"singleclickactivate", FWF_SINGLECLICKACTIVATE},
    {L"nowebview", FWF_NOWEBVIEW},
    {L"hidefilenames", FWF_HIDEFILENAMES},
    {L"checkselect", FWF_CHECKSELECT},
    {L"noenumrefresh", FWF_NOENUMREFRESH},
    {L"nogrouping", FWF_NOGROUPING},
    {L"fullrowselect", FWF_FULLROWSELECT},
    {L"nofilters", FWF_NOFILTERS},
    {L"nocolumnheader", FWF_NOCOLUMNHEADER},
    {L"noheaderinallviews", FWF_NOHEADERINALLVIEWS},
    {L"extendedtiles", FWF_EXTENDEDTILES},
    {L"tricheckselect", FWF_TRICHECKSELECT},
    {L"autocheckselect", FWF_AUTOCHECKSELECT},
    {L"nobrowserviewstate", FWF_NOBROWSERVIEWSTATE},
    {L"subsetgroups", FWF_SUBSETGROUPS},
    {L"usesearchfolder", FWF_USESEARCHFOLDER},
    {L"allowrtlreading", FWF_ALLOWRTLREADING},
};

struct OptionName {
  const wchar_t* name;
  EXPLORER_BROWSER_OPTIONS value;
};

const OptionName kBrowserOptionNames[] = {
    {L"none", EBO_NONE},
    {L"navigateonce", EBO_NAVIGATEONCE},
    {L"showframes", EBO_SHOWFRAMES},
    {L"alwaysnavigate", EBO_ALWAYSNAVIGATE},
    {L"notravellog", EBO_NOTRAVELLOG},
    {L"nowrapperwindow", EBO_NOWRAPPERWINDOW},
    {L"htmlsharepointview", EBO_HTMLSHAREPOINTVIEW},
    {L"noborder", EBO_NOBORDER},
    {L"nopersistviewstate", EBO_NOPERSISTVIEWSTATE},
};

bool IsTokenSeparator(wchar_t character) {
  return character == L' ' || character == L'\t' || character == L',' ||
         character == L';' || character == L'|';
}

std::vector<std::wstring> SplitTokens(const std::wstring& text) {
  std::vector<std::wstring> tokens;
  std::wstring current;
  for (wchar_t character : text) {
    if (IsTokenSeparator(character)) {
      if (!current.empty()) {
        tokens.push_back(current);
        current.clear();
      }
    } else {
      current.push_back(character);
    }
  }
  if (!current.empty()) tokens.push_back(current);
  return tokens;
}

bool TryParseNumber(const std::wstring& token, unsigned long* value) {
  if (token.empty()) return false;

  wchar_t* end = nullptr;
  const unsigned long parsed = ::wcstoul(token.c_str(), &end, 0);
  if (!end || *end != L'\0') return false;

  *value = parsed;
  return true;
}

std::wstring StripEnumPrefix(const std::wstring& token, const wchar_t* prefix) {
  const std::size_t prefix_length = std::wcslen(prefix);
  if (token.size() > prefix_length && ::_wcsnicmp(token.c_str(), prefix, prefix_length) == 0) {
    return token.substr(prefix_length);
  }
  return token;
}

}  // namespace

FileListBox::FileListBox() = default;

FileListBox::~FileListBox() {
  UnregisterHostWindow();
  browser_.Destroy();
}

std::wstring FileListBox::GetType() const {
  return L"FileListBox";
}

void FileListBox::DoInit() {
  __super::DoInit();

  ui::Window* window = GetWindow();
  if (!window || !::IsWindow(window->GetHWND())) return;

  if (browser_.IsCreated() && browser_.GetHostWindow() == window->GetHWND()) return;

  // 重新挂载到别的宿主窗口时重建浏览器，并恢复重建前的目录。
  const std::wstring current_path = browser_.GetCurrentPath();
  DestroyBrowser();
  CreateBrowser();
  if (!current_path.empty()) browser_.NavigateToPath(current_path);
}

void FileListBox::SetWindow(ui::Window* pManager, ui::Box* pParent, bool bInit) {
  __super::SetWindow(pManager, pParent, bInit);

  // bInit 为 true 时父类的 Init() 已经处理创建/重建，这里只保证显式换窗口
  // （bInit 为 false，不触发 Init）时不会把浏览器残留在旧窗口上。
  if (bInit || !browser_.IsCreated()) return;

  ui::Window* window = GetWindow();
  if (!window || window->GetHWND() != browser_.GetHostWindow()) {
    DestroyBrowser();
  }
}

void FileListBox::SetPos(ui::UiRect rc) {
  __super::SetPos(rc);
  ApplyPos();
}

void FileListBox::SetVisible_(bool bVisible) {
  __super::SetVisible_(bVisible);
  ApplyVisible();
}

void FileListBox::SetInternVisible(bool bVisible) {
  __super::SetInternVisible(bVisible);
  ApplyVisible();
}

void FileListBox::SetEnabled(bool bEnable) {
  __super::SetEnabled(bEnable);
  browser_.SetEnabled(bEnable);
}

void FileListBox::SetAttribute(const std::wstring& strName, const std::wstring& strValue) {
  if (strName == L"folder" || strName == L"path") {
    browser_.NavigateToPath(strValue);
  } else if (strName == L"viewmode") {
    FOLDERVIEWMODE view_mode = FVM_DETAILS;
    if (ParseViewMode(strValue, &view_mode)) {
      browser_.SetViewMode(view_mode);
    } else {
      ASSERT(false);
    }
  } else if (strName == L"flags") {
    FOLDERFLAGS flags = FWF_NONE;
    if (ParseFolderFlags(strValue, &flags)) {
      browser_.SetFolderFlags(flags);
    } else {
      ASSERT(false);
    }
  } else if (strName == L"options") {
    EXPLORER_BROWSER_OPTIONS options = EBO_NONE;
    if (ParseBrowserOptions(strValue, &options)) {
      browser_.SetOptions(options);
    } else {
      ASSERT(false);
    }
  } else {
    __super::SetAttribute(strName, strValue);
  }
}

LRESULT FileListBox::MessageHandler(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
  // 宿主窗口即将销毁：IExplorerBrowser::Destroy 必须在子窗口消失前调用，
  // 否则会阻塞消息循环（已实测）。这里不能反注册消息过滤器，
  // 因为 Window 正在遍历过滤器列表。
  if (uMsg == WM_DESTROY) {
    browser_.Destroy();
  }

  bHandled = FALSE;
  return 0;
}

void FileListBox::CreateBrowser() {
  ui::Window* window = GetWindow();
  if (!window) return;

  HWND host = window->GetHWND();
  if (!host || !::IsWindow(host)) return;
  if (browser_.IsCreated()) return;

  // 原生子窗口会盖住 duilib 的绘制结果：父窗口必须裁剪子窗口，否则父窗口每次
  // 重绘都会盖住浏览器视图（与有窗 CEF 控件相同的约束）。
  const LONG style = ::GetWindowLong(host, GWL_STYLE);
  ::SetWindowLong(host, GWL_STYLE, style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);

  const RECT rect = {m_rcItem.left, m_rcItem.top, m_rcItem.right, m_rcItem.bottom};
  if (!browser_.Create(host, rect)) {
    ASSERT(false);  // 常见原因：宿主窗口无效，或 UI 线程未以 STA 初始化 COM
    return;
  }

  applied_rect_ = rect;
  ApplyVisible();
  browser_.SetEnabled(IsEnabled());

  RegisterHostWindow();
}

void FileListBox::DestroyBrowser() {
  UnregisterHostWindow();
  browser_.Destroy();
  applied_rect_ = {};
}

void FileListBox::ApplyPos() {
  if (!browser_.IsCreated()) return;

  const RECT rect = {m_rcItem.left, m_rcItem.top, m_rcItem.right, m_rcItem.bottom};
  if (rect.left == applied_rect_.left && rect.top == applied_rect_.top &&
      rect.right == applied_rect_.right && rect.bottom == applied_rect_.bottom) {
    return;
  }

  browser_.SetRect(rect);
  applied_rect_ = rect;
}

void FileListBox::ApplyVisible() {
  if (!browser_.IsCreated()) return;
  browser_.Show(IsVisible());
}

void FileListBox::RegisterHostWindow() {
  ui::Window* window = GetWindow();
  if (!window) return;
  if (filter_window_ == window) return;

  UnregisterHostWindow();
  window->AddMessageFilter(this);
  filter_window_ = window;
}

void FileListBox::UnregisterHostWindow() {
  if (!filter_window_) return;

  filter_window_->RemoveMessageFilter(this);
  filter_window_ = nullptr;
}

bool FileListBox::ParseViewMode(const std::wstring& text, FOLDERVIEWMODE* view_mode) {
  if (!view_mode) return false;

  const std::wstring token = StripEnumPrefix(text, L"fvm_");

  unsigned long number = 0;
  if (TryParseNumber(token, &number)) {
    if (number < static_cast<unsigned long>(FVM_FIRST) ||
        number > static_cast<unsigned long>(FVM_LAST)) {
      return false;
    }
    *view_mode = static_cast<FOLDERVIEWMODE>(number);
    return true;
  }

  for (const auto& item : kViewModeNames) {
    if (::_wcsicmp(token.c_str(), item.name) == 0) {
      *view_mode = item.value;
      return true;
    }
  }
  return false;
}

bool FileListBox::ParseFolderFlags(const std::wstring& text, FOLDERFLAGS* flags) {
  if (!flags) return false;

  FOLDERFLAGS result = FWF_NONE;
  for (const std::wstring& raw_token : SplitTokens(text)) {
    const std::wstring token = StripEnumPrefix(raw_token, L"fwf_");

    unsigned long number = 0;
    if (TryParseNumber(token, &number)) {
      result |= static_cast<FOLDERFLAGS>(number);
      continue;
    }

    bool matched = false;
    for (const auto& item : kFolderFlagNames) {
      if (::_wcsicmp(token.c_str(), item.name) == 0) {
        result |= item.value;
        matched = true;
        break;
      }
    }
    if (!matched) return false;
  }

  *flags = result;
  return true;
}

bool FileListBox::ParseBrowserOptions(const std::wstring& text, EXPLORER_BROWSER_OPTIONS* options) {
  if (!options) return false;

  EXPLORER_BROWSER_OPTIONS result = EBO_NONE;
  for (const std::wstring& raw_token : SplitTokens(text)) {
    const std::wstring token = StripEnumPrefix(raw_token, L"ebo_");

    unsigned long number = 0;
    if (TryParseNumber(token, &number)) {
      result |= static_cast<EXPLORER_BROWSER_OPTIONS>(number);
      continue;
    }

    bool matched = false;
    for (const auto& item : kBrowserOptionNames) {
      if (::_wcsicmp(token.c_str(), item.name) == 0) {
        result |= item.value;
        matched = true;
        break;
      }
    }
    if (!matched) return false;
  }

  *options = result;
  return true;
}

}  // namespace nim_comp
