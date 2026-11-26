#include "CustomItems.h"
Control* AddSpaceControl(Box* Parent, int Width, int Height) {
    Control* Result = new Control;
    Parent->Add(Result);
    if (Height) Result->SetFixedHeight(Height);
    if (Width) Result->SetFixedWidth(Width);
    return Result;
}