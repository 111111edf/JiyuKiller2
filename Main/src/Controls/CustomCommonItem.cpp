#include "CustomItems.h"
CustomCommonItem::CustomCommonItem(BoxType BoxType)
	: CustomBaseItem(BoxType)
	, TitleTextContainer(new VBox)
	, TitleLabel(new Label)
	, ContentLabel(new Label)
	, Icon(new Control)
{
	Type = ControlType::TypeCustomCommonItem;

	CustomBaseItem::pMainContainer->SetFixedHeight(40);

	TitleTextContainer->Add(TitleLabel);
	TitleTextContainer->Add(ContentLabel);

	pMainContainer->Add(Icon);
	pMainContainer->Add(TitleTextContainer);

	Icon->SetFixedWidth(0);
	Icon->SetFixedHeight(32);
	Icon->SetMargin(UiRect(0, 0, 0, 0));
	TitleLabel->SetClass(L"Content");
	TitleLabel->SetFixedHeight(24);
	ContentLabel->SetClass(L"Content2");
	ContentLabel->SetMinHeight(16);
}
CustomCommonItem::~CustomCommonItem() {
	TitleTextContainer->RemoveAll();
}
void CustomCommonItem::SetTitleText(const std::wstring& Val) {
	TitleLabel->SetText(Val);
}
void CustomCommonItem::SetTitleTextId(const std::wstring& Val) {
	TitleLabel->SetTextId(Val);
}
std::wstring CustomCommonItem::GetTitleText() const {
	return TitleLabel->GetText();
}
void CustomCommonItem::SetContentText(const std::wstring& Val) {
	ContentLabel->SetText(Val);
}
void CustomCommonItem::SetContentTextId(const std::wstring& Val) {
	ContentLabel->SetTextId(Val);
}
std::wstring CustomCommonItem::GetContentText() const {
	return ContentLabel->GetText();
}
void CustomCommonItem::SetIcon(const std::wstring& Val) {
	Icon->SetForeStateImage(ControlStateType::kControlStateNormal, Val);
	bool bIconEmpty = Icon->GetForeStateImage(ControlStateType::kControlStateNormal).empty();
	Icon->SetFixedWidth(bIconEmpty ? 0 : 32);
	Icon->SetMargin(bIconEmpty ? UiRect(0, 0, 0, 0) : UiRect(4, 4, 4, 4));
}
std::wstring CustomCommonItem::GetIcon() const {
	return Icon->GetForeStateImage(ControlStateType::kControlStateNormal);
}
