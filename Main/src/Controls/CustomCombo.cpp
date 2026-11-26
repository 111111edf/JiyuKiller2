#include "CustomItems.h"
CustomCombo::CustomCombo(BoxType BoxType)
	: CustomCommonItem(BoxType)
	, ComboContainer(new VBox)
	, Combo_(new Combo)
	, ComboList(Combo_->GetListBox())
{
	CustomBaseItem::Type = ControlType::TypeCustomCombo;

	ComboContainer->Add(new Control);
	ComboContainer->Add(Combo_);
	ComboContainer->Add(new Control);
	
	pMainContainer->Add(ComboContainer);
	
	ComboContainer->SetFixedWidth(128);
	Combo_->SetFixedHeight(28);
	Combo_->SetTextPadding(UiRect(4, 0, 4, 0));
	Combo_->SetClass(L"Button Combo");
	Combo_->SetTextColor(L"TextWhite");
	ComboList->SetClass(L"ComboList");
	ComboList->AttachSelect(EVENT(OnEvent, EventArgs*));
}
CustomCombo::~CustomCombo() {
	ComboContainer->RemoveAll();
}
void CustomCombo::SetComboList(const std::vector<std::wstring>& Val) {
	Combo_->RemoveAll();
	for (const auto& StringItem : Val) {
		ListContainerElement* Item = new ListContainerElement;
		Item->SetClass(L"ListItem Content");
		Item->SetFixedHeight(24);
		Item->SetText(StringItem);
		Combo_->GetListBox()->Add(Item);
	}
}
DWORD CustomCombo::GetComboCurSel() {
	return Combo_->GetCurSel();
}
bool CustomCombo::SetComboCurSel(int Val) {
	return Combo_->SelectItem(Val);
}
