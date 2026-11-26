#include "CustomItems.h"
CustomBaseItem::CustomBaseItem(BoxType boxtype)
	: Type(ControlType::TypeCustomBaseItem)
	, BoxType_(boxtype)
{
	switch (boxtype) {
		case BoxType::TypeBox: {
			pMainContainer = new Box;
			break;
		}
		case BoxType::TypeVBox: {
			pMainContainer = new VBox;
			break;
		}
		case BoxType::TypeHBox: {
			pMainContainer = new HBox;
			break;
		}
		case BoxType::TypeListBox: {
			pMainContainer = [&]() {
				auto* c = new ListBox;
				c->EnableScrollBar(true);
				c->SetVerScrollUnitPixels(48);
				return c;
			}();
			break;
		}
		case BoxType::TypeBoxButton: {
			pMainContainer = [&]() {
				auto* c = new ButtonBox;
				c->AttachClick(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeVBoxButton: {
			pMainContainer = [&]() {
				auto* c = new ButtonVBox;
				c->AttachClick(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeHBoxButton: {
			pMainContainer = [&]() {
				auto* c = new ButtonHBox;
				c->AttachClick(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeListBoxButton: {
			pMainContainer = [&]() {
				auto* c = new ButtonListbox;
				c->AttachClick(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeBoxCheck: {
			pMainContainer = [&]() {
				auto* c = new CheckBoxBox;
				c->AttachSelect(EVENT(OnEvent, EventArgs*));
				c->AttachUnSelect(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeVBoxCheck: {
			pMainContainer = [&]() {
				auto* c = new CheckVBox;
				c->AttachSelect(EVENT(OnEvent, EventArgs*));
				c->AttachUnSelect(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeHBoxCheck: {
			pMainContainer = [&]() {
				auto* c = new CheckHBox;
				c->AttachSelect(EVENT(OnEvent, EventArgs*));
				c->AttachUnSelect(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		case BoxType::TypeListBoxCheck: {
			pMainContainer = [&]() {
				auto* c = new CheckListbox;
				c->AttachSelect(EVENT(OnEvent, EventArgs*));
				c->AttachUnSelect(EVENT(OnEvent, EventArgs*));
				c->SetClass(L"");
				return c;
			}();
			break;
		}
		default: {
			delete this;
			return;
		}
	}
	if (!pMainContainer) return;
	pMainContainer->SetMargin(UiRect(8, 8, 8, 0));
}
CustomBaseItem::~CustomBaseItem() {
	ClearChildControl();
	if (!pParentContainer) {
		delete pMainContainer;
		return;
	}
	pParentContainer->Remove(pMainContainer);
}
ControlType CustomBaseItem::GetType() {
	return Type;
}
void CustomBaseItem::SetVisible(const bool Val) {
	pMainContainer->SetVisible(Val);
}
bool CustomBaseItem::IsVisible() {
	return pMainContainer->IsVisible();
}
Box* CustomBaseItem::GetContainerControl() {
	return pMainContainer;
}
CustomBaseItem::operator Box* () {
	return pMainContainer;
}
void CustomBaseItem::SetFlag(const ULONG_PTR& Val) {
	uFlag = Val;
}
ULONG_PTR CustomBaseItem::GetFlag() const {
	return uFlag;
}
void CustomBaseItem::SetTag(const std::wstring& Val) {
	Tag = Val;
}
std::wstring CustomBaseItem::GetTag() const {
	return Tag;
}
DWORD CustomBaseItem::AddChildControl(CustomBaseItem* Val) {
	if (!Val) return (DWORD)-1;
	DWORD index = FindChildControl(Val);
	if (index != (DWORD)-1) return index;
	Val->SetParent(pMainContainer);
	ChildControls.push_back(Val);
	return ChildControls.size() - 1;
}
CustomBaseItem* CustomBaseItem::GetChildControl(DWORD Index) {
	return (Index < (DWORD)ChildControls.size()) ? ChildControls[Index] : nullptr;
}
bool CustomBaseItem::SetParent(Box* Val) {
	if (!Val) return false;
	pParentContainer = Val;
	return pParentContainer->Add(pMainContainer);
}
DWORD CustomBaseItem::FindChildControl(CustomBaseItem* Val) {
	auto it = std::find(ChildControls.begin(), ChildControls.end(), Val);
	if (it == ChildControls.end()) return (DWORD)-1;
	return it - ChildControls.begin();
}
bool CustomBaseItem::RemoveChildControl(CustomBaseItem* Val) {
	return RemoveChildControl(FindChildControl(Val));
}
bool CustomBaseItem::RemoveChildControl(DWORD Index) {
	if (!(Index < (DWORD)ChildControls.size())) return false;
	delete ChildControls[Index];
	ChildControls.erase(ChildControls.begin() + Index);
	return true;
}
void CustomBaseItem::RemoveEndChildControl() {
	auto* p = ChildControls.back();
	ChildControls.pop_back();
	delete p;
}
void CustomBaseItem::ClearChildControl() {
	for (auto* Child : ChildControls)
		delete Child;
	ChildControls.clear();
}
DWORD CustomBaseItem::GetChildControlCount() {
	return ChildControls.size();
}
void CustomBaseItem::SetHeight(int Val) {
	pMainContainer->SetFixedHeight(Val);
}
int CustomBaseItem::GetHeight() {
	return pMainContainer->GetHeight();
}
int CustomBaseItem::GetWidth() {
	return pMainContainer->GetWidth();
}
void CustomBaseItem::SetMaxHeight(int Val) {
	pMainContainer->SetMaxHeight(Val);
}
void CustomBaseItem::SetMinHeight(int Val) {
	pMainContainer->SetMinHeight(Val);
}
void CustomBaseItem::SetClass(const std::wstring& Val) {
	Class = Val;
	if (Class.empty()) pMainContainer->SetBkImage(L"");
	pMainContainer->SetClass(Class);
}
std::wstring CustomBaseItem::GetClass() const {
	return Class;
}
void CustomBaseItem::SetEvent(CtrlEvent Val) {
	CallBack = Val;
}
void CustomBaseItem::SetMargin(const UiRect& Val) {
	pMainContainer->SetMargin(Val);
}
bool CustomBaseItem::OnEvent(EventArgs* msg) {
	if (!CallBack) return false;
	CtrlEventArgs Args(Type, this, msg);
	return CallBack(Args);
}
