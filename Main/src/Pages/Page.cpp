#include "Pages.h"
Page::Page(VBox* pParent, int PageID)
	: pParent(pParent)
	, Visible(false)
	, pTabItem(new ListContainerElement)
	, pIcon(new Control)
	, pText(new Label)
	, uFlag(NULL)
	, CurrentChildPage(0)
{
	pTabItem->Add(pIcon);
	pTabItem->Add(pText);
	  
	pIcon->SetMinWidth(32);
	pIcon->SetMinHeight(32);

	pText->SetClass(L"ContentWhite");
	pText->SetMargin(UiRect(40, 0, 0, 0));

	pTabItem->SetClass(L"TabItem");
}
Page::~Page() {
	for (auto* Child : Childs)
		delete Child;
	Childs.clear();
	if (!pParent) {
		delete pIcon;
		delete pText;
		delete pTabItem;
		return;
	}
	pParent->Remove(pIcon);
	pParent->Remove(pText);
	pParent->Remove(pTabItem);
}
DWORD Page::AddChild(CustomBaseItem* Val, CustomTitleBar* Title) {
	if (!Val || !Title) return (DWORD)-1;
	DWORD index = FindChild(Val);
	if (index != (DWORD)-1) return index;
	Childs.push_back(new ChildPage(Title, Val, pParent));
	return Childs.size() - 1;
}
Page::ChildPage* Page::GetChild(DWORD Index) {
	return (Index < (DWORD)Childs.size()) ? Childs[Index] : nullptr;
}
DWORD Page::FindChild(CustomBaseItem* Val, CustomTitleBar* Title) {
	if (!Val && !Title) return -1;
	auto it = std::find_if(Childs.begin(), Childs.end(), [Val, Title](ChildPage* page) {
		return (Val && page->Content == Val) || (Title && page->TitleBar == Title);
	});
	if (it == Childs.end()) return -1;
	return (DWORD)std::distance(Childs.begin(), it);
}
DWORD Page::FindChild(ChildPage* Val) {
	auto it = std::find(Childs.begin(), Childs.end(), Val);
	if (it == Childs.end()) return (DWORD)-1;
	return it - Childs.begin();
}
bool Page::RemoveChild(DWORD Index) {
	if (!(Index < (DWORD)Childs.size())) return false;
	delete Childs[Index];
	Childs.erase(Childs.begin() + Index);
	return true;
}
bool Page::RemoveChild(CustomBaseItem* Val, CustomTitleBar* Title) {
	if (!Val && !Title) return false;
	return RemoveChild(FindChild(Val, Title));
}
bool Page::RemoveChild(ChildPage* Val) {
	if (!Val) return false;
	return RemoveChild(FindChild(Val));
}
void Page::SetVisible(bool Val) {
	Visible = Val;
	_SetVisible(Visible);
}
bool Page::GetVisible() const {
	return Visible;
}
void Page::SetTabItemText(const std::wstring& Text) {
	pText->SetText(Text);
}
void Page::SetTabItemTextId(const std::wstring& Text) {
	pText->SetTextId(Text);
}
void Page::SelectChildPage(DWORD ChildID) {
	for (auto* it : Childs) {
		if (!it) continue;
		it->TitleBar->SetVisible(false);
		it->Content->SetVisible(false);
	}
	Childs[ChildID]->TitleBar->SetVisible(true);
	Childs[ChildID]->Content->SetVisible(true);
	CurrentChildPage = ChildID;
}
DWORD Page::GetChildPageCount() {
	return Childs.size();
}
ListContainerElement* Page::GetTabItem() {
	return pTabItem;
}
void Page::_SetVisible(bool Val) {
	for (int i = 0; i < (int)Childs.size(); ++i) {
		auto* it = Childs[i];
		if (!it) continue;

		bool visible = Val && (i == CurrentChildPage);
		it->TitleBar->SetVisible(visible);
		it->Content->SetVisible(visible);
	}
}
