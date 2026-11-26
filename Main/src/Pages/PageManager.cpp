#include "Pages.h"

PageManager::PageManager(ListBox* ptab, VBox* pParent)
	: pParent(pParent)
	, pTab(ptab)
{
	if (!pTab) return;
	pTab->ReSetLayout(new VLayout);
	pTab->AttachSelect(EVENT(OnSelect, EventArgs*));
}
PageManager::~PageManager() {
	for (auto& it : Pages) {
		PagesKey.erase(it.second);
		delete it.second;
	}
	Pages.clear();
}
Page* PageManager::GetPage(int PageID, bool IsbeDelete) {
	auto it = Pages.find(PageID);
	if (IsbeDelete && it != Pages.end()) {
		PagesKey.erase(it->second);
		delete it->second;
		Pages.erase(it);
		return nullptr;
	}
	if (!pParent) return nullptr;
	Page* page = nullptr;
	if (it == Pages.end()) {
		page = new Page(pParent, PageID);
		Pages.emplace(PageID, page);
		PagesKey.emplace(page, PageID);
		pTab->Add(page->GetTabItem());
	}
	else {
		page = it->second;
	}
	return page;
}
void PageManager::SelectPage(int PageID) {
	Select(Pages[PageID]->GetTabItem());
}
LRESULT PageManager::HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
	//for (const auto& it : Pages) {
	//    if (!it.second) continue;
	//    it.second->HandleMessage(uMsg, wParam, lParam);
	//}
	return 0;
}
bool PageManager::OnSelect(EventArgs* Arg) {
	Control* Item = pTab->GetItemAt(pTab->GetCurSel());
	if (!Item) return false;
	Select(Item);
	return true;
}
void PageManager::Select(Control* SourceItem) {
	for (const auto& it : Pages) {
		ListContainerElement* Item = it.second->GetTabItem();
		it.second->_SetVisible(Item == SourceItem);
		Item->Selected(Item == SourceItem, false);
	}
}
