#include "CustomItems.h"

CustomButton::CustomButton()
	: ButtonContainer(new VBox)
	, Button(new ui::Button)
{
	ItemType = ControlType::TypeCustomButton;

	ButtonContainer->Add(new Control);
	ButtonContainer->Add(Button);
	ButtonContainer->Add(new Control);

	Add(ButtonContainer);

	ButtonContainer->SetFixedWidth(92);
	Button->SetFixedWidth(92);
	Button->SetFixedHeight(28);
	Button->SetClass(L"Button ButtonText");

	Button->AttachClick(EVENT(OnItemEvent, EventArgs*));
}
void CustomButton::SetButtonText(const std::wstring& Val) {
	Button->SetText(Val);
}
void CustomButton::SetButtonTextId(const std::wstring& Val) {
	Button->SetTextId(Val);
}
std::wstring CustomButton::GetButtonText() const {
	return Button->GetText();
}
void CustomButton::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"buttontext") SetButtonText(Value);
	else if (Name == L"buttontextid") SetButtonTextId(Value);
	else CustomCommonItem::SetAttribute(Name, Value);
}
void CustomButton::UpdateEnabled() {
	Button->SetEnabled(m_bEnabled);
	ButtonContainer->SetEnabled(m_bEnabled);
}
