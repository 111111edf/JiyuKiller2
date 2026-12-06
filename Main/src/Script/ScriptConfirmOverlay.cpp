#include "ScriptConfirmOverlay.h"

#include "Common/CustomDefines.h"
#include "Duilib/UIlib.h"
#include "Script/ScriptDispatcher.h"

#include "Base/win32/platform_string_util.h"
#include "logger/LiteLog.hpp"

#include <windows.h>

using namespace ui;

namespace script {
namespace {

std::wstring ToWide(const std::string& utf8) {
	std::wstring wide;
	if (!nbase::win32::MBCSToUnicode(utf8, wide, CP_UTF8)) return std::wstring();
	return wide;
}

/// 长路径在单行 Label 里会省略结尾，这里保留首尾，便于用户判断目标
std::wstring Shorten(const std::wstring& text, size_t limit = 110) {
	if (text.size() <= limit) return text;
	const size_t head = limit / 2;
	const size_t tail = limit - head;
	return text.substr(0, head) + L"..." + text.substr(text.size() - tail);
}

} // namespace

ScriptConfirmOverlay::ScriptConfirmOverlay(Window* window) {
	Build(window);
}

bool ScriptConfirmOverlay::Build(Window* window) {
	if (!window) return false;
	window_ = window;
	layer_ = dynamic_cast<HBox*>(window->FindControl(_ScriptConfirmLayer));
	title_ = dynamic_cast<Label*>(window->FindControl(_ScriptConfirmTitle));
	message_ = dynamic_cast<Label*>(window->FindControl(_ScriptConfirmMessage));
	target_ = dynamic_cast<Label*>(window->FindControl(_ScriptConfirmTarget));
	always_ = dynamic_cast<CheckBox*>(window->FindControl(_ScriptConfirmAlways));
	allow_ = dynamic_cast<Button*>(window->FindControl(_ScriptConfirmAllow));
	deny_ = dynamic_cast<Button*>(window->FindControl(_ScriptConfirmDeny));

	if (!layer_ || !title_ || !message_ || !target_ || !always_ || !allow_ || !deny_) {
		LOG_ERROR_T("SCRIPT", "confirm overlay controls missing in Main.xml");
		layer_ = nullptr;
		return false;
	}

	allow_->AttachClick([this](EventArgs*) -> bool {
		Finish(ConfirmDecision::AllowOnce);
		return true;
	});
	deny_->AttachClick([this](EventArgs*) -> bool {
		Finish(ConfirmDecision::Deny);
		return true;
	});
	return true;
}

void ScriptConfirmOverlay::ApplyText(Label* label, const std::string& utf8) {
	if (!label) return;
	label->SetText(ToWide(utf8));
}

ConfirmDecision ScriptConfirmOverlay::Confirm(const RiskRequest& request) {
	if (!layer_) return ConfirmDecision::Deny;
	if (confirming_) {
		LOG_WARN_T("SCRIPT", "confirm request re-entered, denied");
		return ConfirmDecision::Deny;
	}

	ApplyText(title_, std::string("脚本请求：") + ScriptGuard::RiskKindName(request.kind));
	std::string detail = request.detail;
	if (detail.empty()) detail = "（无说明）";
	ApplyText(message_, "脚本：" + request.script + "    操作：" + detail);
	target_->SetText(L"目标：" + Shorten(ToWide(request.target)));

	always_->Selected(false);
	layer_->SetVisible(true);
	allow_->SetFocus();

	confirming_ = true;
	done_ = false;
	decision_ = ConfirmDecision::Deny;
	PumpModal();
	confirming_ = false;
	layer_->SetVisible(false);

	// 确认期间被推迟的脚本回调在确认结束后继续执行
	if (window_ && ::IsWindow(window_->GetHWND())) {
		::PostMessageW(window_->GetHWND(), kScriptTaskMessage, 0, 0);
	}

	if (done_ && decision_ == ConfirmDecision::AllowOnce && always_->IsSelected()) {
		decision_ = ConfirmDecision::AllowAlways;
	}
	return decision_;
}

void ScriptConfirmOverlay::Finish(ConfirmDecision decision) {
	if (!confirming_ || done_) return;
	decision_ = decision;
	done_ = true;
}

void ScriptConfirmOverlay::PumpModal() {
	MSG msg = {};
	while (!done_) {
		if (!window_ || !::IsWindow(window_->GetHWND())) break;
		const BOOL result = ::GetMessageW(&msg, nullptr, 0, 0);
		if (result == 0) {
			::PostQuitMessage((int)msg.wParam);
			break;
		}
		if (result == -1) break;
		::TranslateMessage(&msg);
		::DispatchMessageW(&msg);
	}
}

} // namespace script
