#include "Pages.h"
Page::Page(ListContainerElement* TabItem)
	: pTabItem(TabItem)
{
}
void Page::AddChild(Control* TitleBar, Control* Content) {
	if (!TitleBar || !Content) return;
	Childs.push_back({ TitleBar, Content });
}
void Page::SelectChildPage(std::size_t ChildIndex) {
	if (ChildIndex >= Childs.size()) return;
	CurrentChildPage = ChildIndex;
	// 页面本身不可见时只记录当前子页面，避免把整个页面显示出来
	if (Visible) SetVisible(true);
}
std::size_t Page::GetChildPageCount() const {
	return Childs.size();
}
void Page::SetVisible(bool Val) {
	Visible = Val;
	for (std::size_t i = 0; i < Childs.size(); ++i) {
		if (!Childs[i].TitleBar || !Childs[i].Content) continue;
		const bool Visible = Val && (i == CurrentChildPage);
		Childs[i].TitleBar->SetVisible(Visible);
		Childs[i].Content->SetVisible(Visible);
	}
}
ListContainerElement* Page::GetTabItem() const {
	return pTabItem;
}
