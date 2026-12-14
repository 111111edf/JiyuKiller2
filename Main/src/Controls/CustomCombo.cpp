#include "CustomItems.h"

CustomCombo::CustomCombo()
	: ComboContainer(new VBox)
	, Combo_(new Combo)
	, ComboList(Combo_->GetListBox())
{
	ItemType = ControlType::TypeCustomCombo;

	ComboContainer->Add(new Control);
	ComboContainer->Add(Combo_);
	ComboContainer->Add(new Control);

	Add(ComboContainer);

	ComboContainer->SetFixedWidth(128);
	Combo_->SetFixedHeight(28);
	Combo_->SetTextPadding(UiRect(4, 0, 4, 0));
	Combo_->SetClass(L"Button Combo");
	Combo_->SetTextColor(L"TextWhite");
	ComboList->SetClass(L"ComboList");
	ComboList->AttachSelect(EVENT(OnItemEvent, EventArgs*));
}
void CustomCombo::SetComboList(const std::vector<std::wstring>& Val) {
	Combo_->RemoveAll();
	for (const auto& StringItem : Val) {
		ListContainerElement* Item = new ListContainerElement;
		Item->SetClass(L"ListItem Content");
		Item->SetFixedHeight(24);
		Item->SetText(StringItem);
		ComboList->Add(Item);
	}
}
void CustomCombo::SetComboListId(const std::wstring& TextId) {
	const std::wstring Text = MutiLanSupport::GetInstance()->GetStringViaID(TextId);
	if (Text.empty()) return;
	const std::list<std::wstring> Items = StringHelper::Split(Text, L" ");
	SetComboList(std::vector<std::wstring>(Items.begin(), Items.end()));
}
DWORD CustomCombo::GetComboCurSel() {
	return Combo_->GetCurSel();
}
bool CustomCombo::SetComboCurSel(int Val) {
	return Combo_->SelectItem(Val);
}
void CustomCombo::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"itemsid") SetComboListId(Value);
	else if (Name == L"items") {
		std::vector<std::wstring> Items;
		for (const auto& Item : StringHelper::Split(Value, L"|")) Items.push_back(Item);
		SetComboList(Items);
	}
	else if (Name == L"cursel") SetComboCurSel(_ttoi(Value.c_str()));
	else CustomCommonItem::SetAttribute(Name, Value);
}
void CustomCombo::UpdateEnabled() {
	Combo_->SetEnabled(m_bEnabled);
	ComboContainer->SetEnabled(m_bEnabled);
	ComboList->SetEnabled(m_bEnabled);
}
