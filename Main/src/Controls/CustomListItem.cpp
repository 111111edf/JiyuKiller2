#include "CustomItems.h"
CustomListItem::CustomListItem()
	: EditButton(new Button)
	, DeleteButton(new Button)
	, Edit(nullptr)
	, Space(new Control)
{
	ItemType = ControlType::TypeCustomListItem;
	SetClass(L"ListItem TextDefault");
	Add(Space);
	Add(EditButton);
	Add(DeleteButton);
	Space->SetMinWidth(DUI_LENGTH_STRETCH);
	Space->AttachMouseEnter(EVENT(OnEvent, EventArgs*));
	Space->AttachMouseLeave(EVENT(OnEvent, EventArgs*));
	EditButton->SetClass(L"Button IconClear");
	EditButton->SetFixedWidth(26);
	EditButton->SetFixedHeight(26);
	EditButton->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	EditButton->AttachMouseEnter(EVENT(OnButtonEvent, EventArgs*));
	EditButton->AttachMouseLeave(EVENT(OnButtonEvent, EventArgs*));
	DeleteButton->SetClass(L"Button IconClear");
	DeleteButton->SetFixedWidth(26);
	DeleteButton->SetFixedHeight(26);
	DeleteButton->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	DeleteButton->AttachMouseEnter(EVENT(OnButtonEvent, EventArgs*));
	DeleteButton->AttachMouseLeave(EVENT(OnButtonEvent, EventArgs*));
}
bool CustomListItem::DoEdit() {
	if (Edit) return true;
	Edit = new RichEdit;
	AddAt(Edit, 0);
	Edit->SetBkColor(0xFFFFFFFF);
	Edit->SetText(this->GetText());
	Edit->SetVerAlignType(kVerAlignCenter);
	Edit->AttachKillFocus(EVENT(OnEditEvent, EventArgs*));
	Edit->AttachMouseEnter(EVENT(OnEditEvent, EventArgs*));
	Edit->AttachMouseLeave(EVENT(OnEditEvent, EventArgs*));
	Edit->SetFocus();
	EditButton->SetClass(L"Button IconCancel");
}
void CustomListItem::ApplyEdit() {
	SetText(Edit->GetText());
	RemoveEdit();
}
void CustomListItem::RemoveEdit() {
	Remove(Edit);
	Edit = nullptr;
	EditButton->SetClass(L"Button IconEdit");
}
void CustomListItem::FocusEdit() {
	Edit->SetFocus();
}
bool CustomListItem::IsDoingEdit() {
	return Edit;
}
void CustomListItem::SetToolButtonVisible(bool Val) {
	EditButton->SetVisible(Val);
	DeleteButton->SetVisible(Val);
}
bool CustomListItem::OnButtonEvent(EventArgs* Msg) {
	Dispatch(Msg);
	if (Msg->pSender == EditButton) {
		return DoEdit();
	}
	else if (Msg->pSender == DeleteButton) {
		if (m_pParent) {
			m_pParent->Remove(this);
			return true;
		}
	}
	return false;
}
bool CustomListItem::OnEditEvent(EventArgs* Msg) {
	bool ret = Dispatch(Msg);
	if (Msg->Type == kEventKillFocus) {
		if (ret) RemoveEdit();
	}
	return ret;
}
bool CustomListItem::MouseEnter(EventArgs& msg) {

	return false;
}
bool CustomListItem::MouseLeave(EventArgs& msg) {
	Control* c = msg.pSender->GetWindow()->FindControl(msg.ptMouse);
	if (!c) return false;
	return c == Space || c == EditButton || c == DeleteButton || c == Edit || c == this;
}
