#include "CustomItems.h"
CustomSwitch::CustomSwitch(BoxType BoxType)
	: CustomCommonItem(BoxType)
	, SwitchContainer(new VBox)
	, Switch(new CheckBox)
{
	CustomBaseItem::Type = ControlType::TypeCustomSwitch;
	SwitchContainer->Add(new Control);
	SwitchContainer->Add(Switch);
	SwitchContainer->Add(new Control);
	
	pMainContainer->Add(SwitchContainer);
	SwitchContainer->SetFixedWidth(44);
	Switch->SetFixedWidth(44);
	Switch->SetFixedHeight(24);
	Switch->SetClass(L"Switch");

	Switch->AttachSelect(EVENT(OnEvent, EventArgs*));
	Switch->AttachUnSelect(EVENT(OnEvent, EventArgs*));
}
CustomSwitch::~CustomSwitch() {
	SwitchContainer->RemoveAll();
}
void CustomSwitch::Check(const bool val) {
	Switch->Selected(val);
}
bool CustomSwitch::Check() {
	return GetCheck();
}
bool CustomSwitch::GetCheck() {
	return Switch->IsSelected();
}
