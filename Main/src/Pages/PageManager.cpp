#include "Pages.h"

PageManager::PageManager(ListBox* Tab)
	: pTab(Tab)
{
	if (!pTab) return;
	pTab->AttachSelect([this](EventArgs* Args) { return OnSelect(Args); });
}
PageManager::~PageManager() {
	for (auto& it : Pages) delete it.second;
	Pages.clear();
}
Page* PageManager::GetPage(int PageID, ListContainerElement* TabItem) {
	auto it = Pages.find(PageID);
	if (it != Pages.end()) return it->second;
	if (!TabItem) return nullptr;
	Page* page = new Page(TabItem);
	Pages.emplace(PageID, page);
	return page;
}
void PageManager::SelectPage(int PageID) {
	auto it = Pages.find(PageID);
	if (it == Pages.end() || !it->second) return;
	Select(it->second->GetTabItem());
}
bool PageManager::OnSelect(EventArgs* Arg) {
	Control* Item = pTab->GetItemAt(pTab->GetCurSel());
	if (!Item) return false;
	Select(Item);
	return true;
}
void PageManager::Select(Control* SourceItem) {
	for (const auto& it : Pages) {
		if (!it.second) continue;
		ListContainerElement* Item = it.second->GetTabItem();
		it.second->SetVisible(Item == SourceItem);
		if (Item) Item->Selected(Item == SourceItem, false);
	}
}
