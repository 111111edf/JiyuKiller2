#include "CustomItems.h"

Control* CtrlEventArgs::GetControl() const {
	return EventCtrl ? EventCtrl->GetControl() : nullptr;
}
bool CustomItem::Dispatch(EventArgs* Msg) {
	if (!CallBack) return false;
	if (!GetControl()) return false;
	CtrlEventArgs Args(ItemType, this, Msg);
	return CallBack(Args);
}
