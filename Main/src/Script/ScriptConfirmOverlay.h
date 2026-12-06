#pragma once

#include "Script/ScriptGuard.h"

#include "Duilib/UIlib.h"

#include <string>

namespace script {

/// <summary>
/// 主窗口内的模态确认层（不新建原生窗口）。
/// 层是 Main.xml 中预置的浮动控件，显示后覆盖整个客户区，并在内部消息循环里等待用户选择；
/// 期间 MainWindow 会拦截关闭消息，脚本引擎也会拒绝重入。
/// </summary>
class ScriptConfirmOverlay : public IConfirmSink {
public:
	explicit ScriptConfirmOverlay(ui::Window* window);
	~ScriptConfirmOverlay() override = default;

	ConfirmDecision Confirm(const RiskRequest& request) override;

	bool IsAvailable() const { return layer_ != nullptr; }
	bool IsConfirming() const { return confirming_; }

private:
	bool Build(ui::Window* window);
	void ApplyText(ui::Label* label, const std::string& utf8);
	void Finish(ConfirmDecision decision);
	void PumpModal();

	ui::Window* window_ = nullptr;
	ui::HBox* layer_ = nullptr;
	ui::Label* title_ = nullptr;
	ui::Label* message_ = nullptr;
	ui::Label* target_ = nullptr;
	ui::CheckBox* always_ = nullptr;
	ui::Button* allow_ = nullptr;
	ui::Button* deny_ = nullptr;

	bool confirming_ = false;
	bool done_ = false;
	ConfirmDecision decision_ = ConfirmDecision::Deny;
};

} // namespace script
