#include "CustomItems.h"
#include "Core/main/main.h"
#include "Core/utils/Tool.h"
CustomhKeyPanel::CustomhKeyPanel()
	: IsModifinghKey(false)
	, pDesthKey(nullptr)
	, Space1(new Control)
	, Space2(new Control)
	, DisplayKeys(new HBox)
	, ToolButtons(new HBox)
	, ToolButtonsContainer(new VBox)
	, DisplayKeysContainer(new VBox)
	, ButtonClear(new Button)
	, ButtonCancel(new Button)
	, ButtonApply(new Button)
{
	ItemType = ControlType::TypeCustomhKeyPanel;

	Space1->SetFixedWidth(4);
	Space2->SetFixedWidth(4);
	DisplayKeys->SetFixedHeight(24);
	DisplayKeysContainer->Add(new Control);
	DisplayKeysContainer->Add(DisplayKeys);
	DisplayKeysContainer->Add(new Control);
	ToolButtons->Add(ButtonClear);
	ToolButtons->Add(Space1);
	ToolButtons->Add(ButtonCancel);
	ToolButtons->Add(Space2);
	ToolButtons->Add(ButtonApply);
	ToolButtonsContainer->Add(new Control);
	ToolButtonsContainer->Add(ToolButtons);
	ToolButtonsContainer->Add(new Control);

	Add(DisplayKeysContainer);
	
	ToolButtons->SetFixedHeight(28);

	ButtonClear->SetClass(L"Button IconClear");
	ButtonClear->SetFixedWidth(28);
	ButtonClear->SetFixedHeight(28);
	ButtonClear->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	ButtonCancel->SetClass(L"Button IconCancel");
	ButtonCancel->SetFixedWidth(28);
	ButtonCancel->SetFixedHeight(28);
	ButtonCancel->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	ButtonApply->SetClass(L"Button IconEdit");
	ButtonApply->SetFixedWidth(28);
	ButtonApply->SetFixedHeight(28);
	ButtonApply->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	
	Add(ToolButtonsContainer);

	TitleTextContainer->SetFixedWidth(192);
	ToolButtonsContainer->SetFixedWidth(92);
	AttachBubbledEvent(kEventKeyDown, EVENT(OnKeyDown, EventArgs*));
	UpdateButtonIcon();
}
bool CustomhKeyPanel::SetDesthKey(CustomhKey* Dest) {
	if (!Dest) return false;
	pDesthKey = Dest;
	return true;
}
CustomhKey* CustomhKeyPanel::GetDesthKey() const {
	return pDesthKey;
}
bool CustomhKeyPanel::OnKeyDown(EventArgs* Args) {
	if (!IsModifinghKey) return false;
	hKey.AddKey(Args->wParam);
	AddDisplayKey(Args->wParam);
	return true;
}
void CustomhKeyPanel::KillFocus() {
	if (!IsModifinghKey) return;
	hKey.ClearAllKey();
	GetKey();
	UpdateDisplayKey();
	IsModifinghKey = false;
	Main::IsModifinghKey = IsModifinghKey;
	UpdateButtonIcon();
}
void CustomhKeyPanel::UpdateEnabled() {
	DisplayKeys->SetEnabled(m_bEnabled);
	DisplayKeysContainer->SetEnabled(m_bEnabled);
	ToolButtons->SetEnabled(m_bEnabled);
	ToolButtonsContainer->SetEnabled(m_bEnabled);
	ButtonClear->SetEnabled(m_bEnabled);
	ButtonApply->SetEnabled(m_bEnabled);
	ButtonCancel->SetEnabled(m_bEnabled);
	Space1->SetEnabled(m_bEnabled);
	Space2->SetEnabled(m_bEnabled);
}
void CustomhKeyPanel::AddDisplayKey(int key) {
	Label* pLabel = new Label;
	if (!pLabel) return;
	pLabel->SetName(_T("key"));
	pLabel->SetTextPadding({ 4, 0, 4, 0 });
	pLabel->SetText(GetKeyNameByCode(key).c_str());
	pLabel->SetClass(L"Content");
	pLabel->SetBorderSize(UiRect(1, 1, 1, 1));
	pLabel->SetBorderColor(L"ThemeTransparent1");
	Control* pCtrl = new Control;
	if (!pCtrl) return;
	pCtrl->SetFixedWidth(2);
	DisplayKeys->Add(pLabel);
	DisplayKeys->Add(pCtrl);
}
void CustomhKeyPanel::ClearDisplayKey() {
	DisplayKeys->RemoveAll();
}
void CustomhKeyPanel::UpdateDisplayKey() {
	ClearDisplayKey();
	if (hKey.Key.size() <= 0) return;
	for (int hkey : hKey.Key) AddDisplayKey(hkey);
}
void CustomhKeyPanel::ApplyKey() {
	if (!pDesthKey) return;
	*pDesthKey = hKey;
}
void CustomhKeyPanel::GetKey() {
	if (!pDesthKey) return;
	hKey = *pDesthKey;
}
void CustomhKeyPanel::UpdateButtonIcon() {
	ButtonApply->SetClass(IsModifinghKey ? L"Button IconApply" : L"Button IconEdit");
	ButtonCancel->SetVisible(IsModifinghKey);
	Space1->SetVisible(IsModifinghKey);
	ButtonClear->SetVisible(IsModifinghKey);
	Space2->SetVisible(IsModifinghKey);
	ToolButtonsContainer->SetFixedWidth(IsModifinghKey ? 92 : 28);
}
bool CustomhKeyPanel::OnButtonEvent(EventArgs* Msg) {
	// 先通知外部事件回调（与复合项的事件转发语义一致），再处理内部按钮逻辑
	Dispatch(Msg);
	if (Msg->pSender == ButtonApply) {
		IsModifinghKey = !IsModifinghKey;
		if (IsModifinghKey) {
			GetKey();
			UpdateDisplayKey();
			SetFocus();
		}
		else {
			ApplyKey();
			hKey.ClearAllKey();
		}
		Main::IsModifinghKey = IsModifinghKey;
		UpdateButtonIcon();
		return true;
	}
	else if (Msg->pSender == ButtonClear) {
		hKey.ClearAllKey();
		ClearDisplayKey();
		UpdateButtonIcon();
		return true;
	}
	else if (Msg->pSender == ButtonCancel) {
		if (!IsModifinghKey) return false;
		hKey.ClearAllKey();
		GetKey();
		UpdateDisplayKey();
		IsModifinghKey = false;
		Main::IsModifinghKey = IsModifinghKey;
		UpdateButtonIcon();
		return true;
	}
	hKey.ClearAllKey();
	GetKey();
	UpdateDisplayKey();
	IsModifinghKey = false;
	Main::IsModifinghKey = IsModifinghKey;
	UpdateButtonIcon();
	return false;
}
