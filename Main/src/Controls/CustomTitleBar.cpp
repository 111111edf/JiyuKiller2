#include "CustomItems.h"
CustomTitleBar::CustomTitleBar(BoxType BoxType)
	: CustomBaseItem(BoxType)
	, BackButton(new Button)
	, Title(new Label)
{
	CustomBaseItem::Type = ControlType::TypeCustomTitleBar;
	pMainContainer->SetFixedHeight(32);
	pMainContainer->Add(BackButton);
	pMainContainer->Add(Title);
	Control* TempControl = new Control;
	TempControl->SetFixedWidth(16);
	pMainContainer->Add(TempControl);
	BackButton->SetClass(L"Button IconBack");
	BackButton->SetMargin(UiRect(0, 0, 8, 0));
	BackButton->SetFixedWidth(28);
	BackButton->SetFixedHeight(28);
	BackButton->SetName(L"BackButton");
	Title->SetClass(L"h1Black");
	Title->SetVerAlignType(kVerAlignCenter);
	BackButton->AttachClick(EVENT(OnEvent, EventArgs*));
}
CustomTitleBar::~CustomTitleBar() {

}
void CustomTitleBar::SetBackButtonVisible(bool Val) {
	BackButton->SetVisible(Val);
}
bool CustomTitleBar::GetBackButtonVisible() {
	return BackButton->IsVisible();
}
void CustomTitleBar::SetTitle(const std::wstring& Val) {
	Title->SetText(Val);
}
void CustomTitleBar::SetTitleTextId(const std::wstring& Val) {
	Title->SetTextId(Val);
}
std::wstring CustomTitleBar::GetTitle() const {
	return Title->GetText();
}
