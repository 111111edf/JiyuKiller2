#include "CustomItems.h"
#include "Core/main/main.h"
#include "Core/utils/Tool.h"
CustomhKeyPanel::CustomhKeyPanel(BoxType BoxType)
	: CustomCommonItem(BoxType)
	, IsModifinghKey(false)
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
	CustomBaseItem::Type = ControlType::TypeCustomhKeyPanel;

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

	pMainContainer->Add(DisplayKeysContainer);
	
	ToolButtons->SetFixedHeight(28);

	ButtonClear->SetClass(L"Button IconClear");
	ButtonClear->SetFixedWidth(28);
	ButtonClear->SetFixedHeight(28);
	ButtonClear->AttachClick(EVENT(OnEvent, EventArgs*));
	ButtonCancel->SetClass(L"Button IconCancel");
	ButtonCancel->SetFixedWidth(28);
	ButtonCancel->SetFixedHeight(28);
	ButtonCancel->AttachClick(EVENT(OnEvent, EventArgs*));
	ButtonApply->SetClass(L"Button IconEdit");
	ButtonApply->SetFixedWidth(28);
	ButtonApply->SetFixedHeight(28);
	ButtonApply->AttachClick(EVENT(OnEvent, EventArgs*));
	
	pMainContainer->Add(ToolButtonsContainer);

	TitleTextContainer->SetFixedWidth(192);
	ToolButtonsContainer->SetFixedWidth(92);
	pMainContainer->AttachBubbledEvent(kEventKeyDown, EVENT(OnKeyDown, EventArgs*));
	UpdateButtonIcon();
}
CustomhKeyPanel::~CustomhKeyPanel() {
	DisplayKeysContainer->RemoveAll();
	ToolButtonsContainer->RemoveAll();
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
void CustomhKeyPanel::SetTitleText(const std::wstring& Val) {
	CustomCommonItem::SetTitleText(Val);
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
bool CustomhKeyPanel::OnEvent(EventArgs* msg) {
	CustomCommonItem::OnEvent(msg);
	if (msg->pSender == ButtonApply) {
		IsModifinghKey = !IsModifinghKey;
		if (IsModifinghKey) {
			GetKey();
			UpdateDisplayKey();
			pMainContainer->SetFocus();
		}
		else {
			ApplyKey();
			hKey.ClearAllKey();
		}
		Main::IsModifinghKey = IsModifinghKey;
		UpdateButtonIcon();
		return true;
	}
	else if (msg->pSender == ButtonClear) {
		hKey.ClearAllKey();
		ClearDisplayKey();
		UpdateButtonIcon();
		return true;
	}
	else if (msg->pSender == ButtonCancel) {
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