#include "CustomItems.h"
CustomButton::CustomButton(BoxType BoxType)
    : CustomCommonItem(BoxType)
    , ButtonContainer(new VBox)
    , Button(new ui::Button)
{
    CustomBaseItem::Type = ControlType::TypeCustomButton;

    ButtonContainer->Add(new Control);
    ButtonContainer->Add(Button);
    ButtonContainer->Add(new Control);
    
    pMainContainer->Add(ButtonContainer);

    ButtonContainer->SetFixedWidth(92);
    Button->SetFixedWidth(92);
    Button->SetFixedHeight(28);
    Button->SetClass(L"Button ButtonText");

    Button->AttachClick(EVENT(OnEvent, EventArgs*));
}
CustomButton::~CustomButton() {
    ButtonContainer->RemoveAll();
}
void CustomButton::SetButtonText(const std::wstring& Val) {
    Button->SetText(Val);
}
void CustomButton::SetButtonTextId(const std::wstring& Val) {
    Button->SetTextId(Val);
}
std::wstring CustomButton::GetButtonText() const {
    return Button->GetText();
}
