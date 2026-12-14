#include "CustomItems.h"
CustomListItem::CustomListItem()
	: EditButton(new Button)
	, DeleteButton(new Button)
	, Edit(nullptr)
	, Title(new Label)
	, CheckIcon(new CheckBox)
	, EnableToolButton(true)
{
	ItemType = ControlType::TypeCustomListItem;
	SetClass(L"ListItem");
	SetMargin(UiRect(0, 0, 0, 0));
	Add(CheckIcon);
	Add(Title);
	Add(EditButton);
	Add(DeleteButton);
	Title->SetFixedWidth(DUI_LENGTH_STRETCH); // 行内占满剩余宽度；SetMinWidth 只是下限钳制，不负责拉伸
	Title->SetClass(L"Content");
	Title->AttachMouseEnter(EVENT(OnMouseEvent, EventArgs*));
	Title->AttachMouseLeave(EVENT(OnMouseEvent, EventArgs*));
	EditButton->SetClass(L"Button IconEdit");
	EditButton->SetFixedWidth(26);
	EditButton->SetFixedHeight(26);
	EditButton->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	EditButton->AttachMouseEnter(EVENT(OnMouseEvent, EventArgs*));
	EditButton->AttachMouseLeave(EVENT(OnMouseEvent, EventArgs*));
	DeleteButton->SetClass(L"Button IconClear");
	DeleteButton->SetFixedWidth(26);
	DeleteButton->SetFixedHeight(26);
	DeleteButton->AttachClick(EVENT(OnButtonEvent, EventArgs*));
	DeleteButton->AttachMouseEnter(EVENT(OnMouseEvent, EventArgs*));
	DeleteButton->AttachMouseLeave(EVENT(OnMouseEvent, EventArgs*));
	CheckIcon->SetFixedWidth(26);
	CheckIcon->SetFixedHeight(26);
	CheckIcon->SetClass(L"CheckBox");
	SetToolButtonVisible(false);
}
bool CustomListItem::DoEdit() {
	if (Edit) return true;
	Title->SetVisible(false);
	CheckIcon->SetVisible(false);
	Edit = new RichEdit;
	// 单行输入框：RichEdit 的原生窗口在挂到窗口（AddAt）时按 m_lTwhStyle 创建（RichEdit::DoInit），
	// 所以样式必须在 AddAt 之前设置，否则会按默认的 ES_MULTILINE 创建成多行输入框
	Edit->SetWinStyle(ES_LEFT | ES_AUTOHSCROLL);
	AddAt(Edit, 1);
	Edit->SetBkColor(0xFFFFFFFF);
	Edit->SetText(this->GetTitleText());
	Edit->SetVerAlignType(kVerAlignCenter);
	Edit->AttachKillFocus(EVENT(OnEditEvent, EventArgs*));
	Edit->AttachMouseEnter(EVENT(OnEditEvent, EventArgs*));
	Edit->AttachMouseLeave(EVENT(OnEditEvent, EventArgs*));
	Edit->SetFocus();
	EditButton->SetClass(L"Button IconCancel");
	return true;
}
void CustomListItem::ApplyEdit() {
	if (!Edit) return;
	SetTitleText(Edit->GetText());
	RemoveEdit();
}
void CustomListItem::RemoveEdit() {
	Remove(Edit);
	Edit = nullptr;
	EditButton->SetClass(L"Button IconEdit");
	Title->SetVisible(true);
	CheckIcon->SetVisible(EnableCheckIcon);
}
void CustomListItem::FocusEdit() {
	if (!Edit) return;
	Edit->SetFocus();
}
bool CustomListItem::IsDoingEdit() {
	return Edit;
}
void CustomListItem::SetCheckIconVisible(bool Val) {
	CheckIcon->SetVisible(Val);
	EnableCheckIcon = CheckIcon->IsVisible();
}
bool CustomListItem::GetCheckIconVisible() const {
	return CheckIcon->IsVisible();
}
void CustomListItem::SetCheckIconStatus(bool Val) {
	CheckIcon->Selected(Val);
}
bool CustomListItem::GetCheckIconStatus() const {
	return CheckIcon->IsSelected();
}
void CustomListItem::SetEnableToolButton(bool Val) {
	EnableToolButton = Val;
}
bool CustomListItem::GetEnableToolButton() const {
	return EnableToolButton;
}
void CustomListItem::SetTitleText(const std::wstring& strText) {
	Title->SetText(strText);
}
void CustomListItem::SetTitleTextId(const std::wstring& strText) {
	Title->SetTextId(strText);
}
std::wstring CustomListItem::GetTitleText() const {
	return Title->GetText();
}
void CustomListItem::SetEditCommitCallback(CtrlEvent Val) {
	EditCommitCallback_ = std::move(Val);
}
void CustomListItem::SetDeleteCallback(CtrlEvent Val) {
	DeleteCallback_ = std::move(Val);
}
void CustomListItem::SetToolButtonVisible(bool Val) {
	EditButton->SetVisible(Val);
	DeleteButton->SetVisible(Val);
}
bool CustomListItem::OnMouseEvent(EventArgs* Msg) {
	bool ret = Dispatch(Msg);
	if (Msg->Type == kEventMouseEnter)
		return MouseEnter(*Msg);
	if (Msg->Type == kEventMouseLeave)
		return MouseLeave(*Msg);
	return ret;
}
bool CustomListItem::OnButtonEvent(EventArgs* Msg) {
	bool ret = Dispatch(Msg);
	if (Msg->pSender == EditButton) {
		if (IsDoingEdit()) {
			RemoveEdit();
			return ret;
		}
		return DoEdit();
	}
	else if (Msg->pSender == DeleteButton) {
		// 先由外部回调决定能否删除（例如确认框取消）；未设置回调时按默认行为删除。
		// 回调里若已把本项从父容器移除，这里不再重复移除。
		if (DeleteCallback_) {
			CtrlEventArgs Args(ItemType, this, Msg);
			if (!DeleteCallback_(Args))
				return true;
		}
		RemoveEdit();
		if (m_pParent) m_pParent->Remove(this);
		return true;
	}
	return ret;
}
bool CustomListItem::OnEditEvent(EventArgs* Msg) {
	bool ret = Dispatch(Msg);
	if (!Edit) return ret;
	if (Msg->Type == kEventKillFocus) {
		Control* c = Msg->pSender->GetWindow()->FindControl(Msg->ptMouse);
		if (c == Title || c == EditButton || c == DeleteButton || c == Edit || c == this) return ret;
		// 有提交回调时由回调决定：true 应用并退出编辑；false 丢弃本次编辑（不写回行文本），输入框保留
		if (EditCommitCallback_) {
			std::wstring Text = Edit->GetText();
			CtrlEventArgs Args(ItemType, this, Msg, &Text); // 入参：输入框当前文本（const std::wstring*）
			if (EditCommitCallback_(Args))
				ApplyEdit();
			return true;
		}
		if (ret) RemoveEdit();
	}
	else if (Msg->Type == kEventMouseEnter) {
		if (EnableToolButton) SetToolButtonVisible(true);
	}
	else if (Msg->Type == kEventMouseLeave) {
		Control* c = Msg->pSender->GetWindow()->FindControl(Msg->ptMouse);
		if (c == Title || c == EditButton || c == DeleteButton || c == Edit || c == this) return ret;
		if (EnableToolButton) SetToolButtonVisible(false);
	}
	return ret;
}
void CustomListItem::UpdateEnabled() {
	if (Edit) Edit->SetEnabled(m_bEnabled);
	Title->SetEnabled(m_bEnabled);
	CheckIcon->SetEnabled(m_bEnabled);
	EditButton->SetEnabled(m_bEnabled);
	DeleteButton->SetEnabled(m_bEnabled);
}
bool CustomListItem::MouseEnter(EventArgs& msg) {
	bool ret = Control::MouseEnter(msg);
	if (EnableToolButton) SetToolButtonVisible(true);
	return ret;
}
bool CustomListItem::MouseLeave(EventArgs& msg) {
	bool ret = Control::MouseLeave(msg);
	Control* c = msg.pSender->GetWindow()->FindControl(msg.ptMouse);
	if (c == Title || c == EditButton || c == DeleteButton || c == Edit || c == this) return ret;
	if (EnableToolButton) SetToolButtonVisible(false);
	return ret;
}
