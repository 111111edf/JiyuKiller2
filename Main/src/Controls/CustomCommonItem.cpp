#include "CustomItems.h"

CustomCommonItem::CustomCommonItem()
	: TitleTextContainer(new VBox)
	, TitleLabel(new Label)
	, ContentLabel(new Label)
	, Icon(new Control)
{
	ItemType = ControlType::TypeCustomCommonItem;

	SetFixedHeight(40);

	TitleTextContainer->Add(TitleLabel);
	TitleTextContainer->Add(ContentLabel);

	Add(Icon);
	Add(TitleTextContainer);

	Icon->SetFixedWidth(0);
	Icon->SetFixedHeight(32);
	Icon->SetMargin(UiRect(0, 0, 0, 0));
	TitleLabel->SetClass(L"Content");
	TitleLabel->SetFixedHeight(24);
	ContentLabel->SetClass(L"Content2");
	ContentLabel->SetMinHeight(16);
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
	const bool bIconEmpty = Icon->GetForeStateImage(ControlStateType::kControlStateNormal).empty();
	Icon->SetFixedWidth(bIconEmpty ? 0 : 32);
	Icon->SetMargin(bIconEmpty ? UiRect(0, 0, 0, 0) : UiRect(4, 4, 4, 4));
}
std::wstring CustomCommonItem::GetIcon() const {
	return Icon->GetForeStateImage(ControlStateType::kControlStateNormal);
}
void CustomCommonItem::SetAttribute(const std::wstring& Name, const std::wstring& Value) {
	if (Name == L"titletext") SetTitleText(Value);
	else if (Name == L"titletextid") SetTitleTextId(Value);
	else if (Name == L"contenttext") SetContentText(Value);
	else if (Name == L"contenttextid") SetContentTextId(Value);
	else if (Name == L"icon") SetIcon(Value);
	else CustomBaseItem<HBox>::SetAttribute(Name, Value);
}
void CustomCommonItem::UpdateEnabled() {
	TitleLabel->SetEnabled(m_bEnabled);
	ContentLabel->SetEnabled(m_bEnabled);
	TitleTextContainer->SetEnabled(m_bEnabled);
	Icon->SetEnabled(m_bEnabled);
}
