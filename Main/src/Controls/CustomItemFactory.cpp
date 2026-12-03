#include "CustomItemFactory.h"

#include "CustomItems.h"
#include "CustomVideoPlayer.h"

ui::Control* CreateCustomControl(const std::wstring& Tag) {
	if (Tag == DUI_CTR_CUSTOM_COMMONITEM) return new CustomCommonItem;
	if (Tag == DUI_CTR_CUSTOM_SWITCH) return new CustomSwitch;
	if (Tag == DUI_CTR_CUSTOM_BUTTON) return new CustomButton;
	if (Tag == DUI_CTR_CUSTOM_HKEYPANEL) return new CustomhKeyPanel;
	if (Tag == DUI_CTR_CUSTOM_COMBO) return new CustomCombo;
	if (Tag == DUI_CTR_CUSTOM_EDIT) return new CustomEdit;
	if (Tag == DUI_CTR_CUSTOM_TITLEBAR) return new CustomTitleBar;
	if (Tag == DUI_CTR_VIDEO_PLAYER) return new VideoPlayerControl;
	if (Tag == DUI_CTR_CUSTOM_LISTITEM) return new CustomListItem;
	return nullptr;
}
