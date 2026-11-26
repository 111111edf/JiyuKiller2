#pragma once
#include "Duilib/UIlib.h"
using namespace ui;
class VideoPlayerControl : public Control {
	void* framedata;
	HDC videoDC;
	SIZE videosize;
protected:
	virtual void Paint(IRenderContext* pRender, const UiRect& rcPaint) override;
public:
	void SetVideoDC(HDC videodc);
	void SetVideoSize(SIZE size);
	void SetVideoSize(LONG cx, LONG cy);
	HDC GetVideoDC();
};