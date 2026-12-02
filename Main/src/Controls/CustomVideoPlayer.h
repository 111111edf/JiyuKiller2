#pragma once
#include "Duilib/UIlib.h"
using namespace ui;
/// 视频画面控件 XML 标签
#define DUI_CTR_VIDEO_PLAYER	L"VideoPlayer"
/// 把外部 HDC 上的画面拉伸绘制到控件区域的控件
class VideoPlayerControl : public Control {
	void* framedata = nullptr;
	HDC videoDC = NULL;
	SIZE videosize = { 0, 0 };
protected:
	virtual void Paint(IRenderContext* pRender, const UiRect& rcPaint) override;
public:
	virtual std::wstring GetType() const override { return DUI_CTR_VIDEO_PLAYER; }
	void SetVideoDC(HDC videodc);
	void SetVideoSize(SIZE size);
	void SetVideoSize(LONG cx, LONG cy);
	HDC GetVideoDC();
};
