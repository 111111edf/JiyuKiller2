#include "CustomItems.h"
CustomEdit::CustomEdit(BoxType BoxType)
	: CustomCommonItem(BoxType)
	, EditContainer(new VBox)
	, Edit(new RichEdit)
{
	CustomBaseItem::Type = ControlType::TypeCustomEdit;

	EditContainer->Add(new Control);
	EditContainer->Add(Edit);
	EditContainer->Add(new Control);

	pMainContainer->Add(EditContainer);

	EditContainer->SetFixedWidth(128);
	Edit->SetFixedHeight(28);
	Edit->SetClass(L"Edit EditText");
	Edit->SetWinStyle(ES_AUTOHSCROLL);
	Edit->SetTextVerAlignType(kVerAlignCenter);
	Edit->AttachTextChange(EVENT(OnEvent, EventArgs*));
	Edit->AttachKillFocus(EVENT(OnEvent, EventArgs*));
}
CustomEdit::~CustomEdit() {
	EditContainer->RemoveAll();
}
void CustomEdit::SetEditContentText(const std::wstring& Val) {
	Edit->SetText(Val);
}
void CustomEdit::SetEditContentTextId(const std::wstring& Val) {
	Edit->SetTextId(Val);
}
std::wstring CustomEdit::GetEditContentText() const {
	return Edit->GetText();
}
void CustomEdit::SetInputType(EditBoxInputType Val) {
	Edit->SetInputType(Val);
}
void CustomEdit::SetEditBoxWidth(DWORD Val) {
	Edit->SetFixedWidth(Val);
}
