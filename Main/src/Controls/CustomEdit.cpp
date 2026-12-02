#include "CustomItems.h"

CustomEdit::CustomEdit()
	: EditContainer(new VBox)
	, Edit(new RichEdit)
{
	ItemType = ControlType::TypeCustomEdit;

	EditContainer->Add(new Control);
	EditContainer->Add(Edit);
	EditContainer->Add(new Control);

	Add(EditContainer);

	EditContainer->SetFixedWidth(128);
	Edit->SetFixedHeight(28);
	Edit->SetClass(L"Edit EditText");
	Edit->SetWinStyle(ES_AUTOHSCROLL);
	Edit->SetTextVerAlignType(kVerAlignCenter);
	// 光标位置默认固定在文本区内（2,2）：RichEdit 的自绘光标按此坐标绘制，
	// 不设置时初始坐标是 (0,0)，会紧贴控件边缘；可用 XML 的 caretpos 覆盖
	SetCaretPos(2, 2);
	Edit->AttachTextChange(EVENT(OnItemEvent, EventArgs*));
	Edit->AttachKillFocus(EVENT(OnItemEvent, EventArgs*));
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
	EditContainer->SetFixedWidth(Val);
}
void CustomEdit::SetCaretPos(int X, int Y) {
	Edit->SetCaretPos(X, Y);
}
void CustomEdit::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"edittext") SetEditContentText(Value);
	else if (Name == L"edittextid") SetEditContentTextId(Value);
	else if (Name == L"editwidth") SetEditBoxWidth(_ttoi(Value.c_str()));
	else if (Name == L"caretpos") {
		// 光标坐标由 RichEdit 的 XML 属性实现（RichEdit::SetAttribute），这里只转发，不重复解析
		Edit->SetAttribute(Name, Value);
	}
	else if (Name == L"inputtype") {
		if (Value == L"number") SetInputType((EditBoxInputType)(EditBoxInputType::NoLetter | EditBoxInputType::NoOtherChar));
		else if (Value == L"letter") SetInputType((EditBoxInputType)(EditBoxInputType::NoNumber | EditBoxInputType::NoOtherChar));
		else if (Value == L"alnum") SetInputType(EditBoxInputType::NoOtherChar);
		else SetInputType(EditBoxInputType::All);
	}
	else CustomCommonItem::SetAttribute(Name, Value);
}
