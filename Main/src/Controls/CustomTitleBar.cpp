#include "CustomItems.h"

CustomTitleBar::CustomTitleBar()
	: BackButton(new Button)
	, Title(new Label)
{
	ItemType = ControlType::TypeCustomTitleBar;
	SetFixedHeight(32);
	Add(BackButton);
	Add(Title);
	Control* TempControl = new Control;
	TempControl->SetFixedWidth(16);
	Add(TempControl);
	BackButton->SetClass(L"Button IconBack");
	BackButton->SetMargin(UiRect(0, 0, 8, 0));
	BackButton->SetFixedWidth(28);
	BackButton->SetFixedHeight(28);
	BackButton->SetName(L"BackButton");
	Title->SetClass(L"h1Black");
	Title->SetVerAlignType(kVerAlignCenter);
	BackButton->AttachClick(EVENT(OnItemEvent, EventArgs*));
}
void CustomTitleBar::SetBackButtonVisible(bool Val) {
	BackButton->SetVisible(Val);
}
bool CustomTitleBar::GetBackButtonVisible() {
	return BackButton->IsVisible();
}
void CustomTitleBar::SetTitle(const std::wstring& Val) {
	Title->SetText(Val);
}
void CustomTitleBar::SetTitleTextId(const std::wstring& Val) {
	Title->SetTextId(Val);
}
std::wstring CustomTitleBar::GetTitle() const {
	return Title->GetText();
}
void CustomTitleBar::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"titletext") SetTitle(Value);
	else if (Name == L"titletextid") SetTitleTextId(Value);
	else if (Name == L"backbutton") SetBackButtonVisible(Value == L"true");
	else CustomBaseItem<HBox>::SetAttribute(Name, Value);
}
void CustomTitleBar::UpdateEnabled() {
	BackButton->SetEnabled(m_bEnabled);
	Title->SetEnabled(m_bEnabled);
}
