#include "CustomItems.h"

CustomSwitch::CustomSwitch()
	: SwitchContainer(new VBox)
	, Switch(new CheckBox)
{
	ItemType = ControlType::TypeCustomSwitch;

	SwitchContainer->Add(new Control);
	SwitchContainer->Add(Switch);
	SwitchContainer->Add(new Control);

	Add(SwitchContainer);
	SwitchContainer->SetFixedWidth(44);
	Switch->SetFixedWidth(44);
	Switch->SetFixedHeight(24);
	Switch->SetClass(L"Switch");

	Switch->AttachSelect(EVENT(OnItemEvent, EventArgs*));
	Switch->AttachUnSelect(EVENT(OnItemEvent, EventArgs*));
}
void CustomSwitch::Check(const bool Val) {
	Switch->Selected(Val);
}
bool CustomSwitch::Check() {
	return GetCheck();
}
bool CustomSwitch::GetCheck() {
	return Switch->IsSelected();
}
void CustomSwitch::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"selected") Check(Value == L"true");
	else CustomCommonItem::SetAttribute(Name, Value);
}
void CustomSwitch::UpdateEnabled() {
	SwitchContainer->SetEnabled(m_bEnabled);
	Switch->SetEnabled(m_bEnabled);
}
