#pragma once
#include "Duilib/UIlib.h"
using namespace ui;
/// 视频画面控件 XML 标签
#define DUI_CTR_VIDEO_PLAYER	L"VideoPlayer"
/// 把外部画面绘制到控件区域的控件。
/// 画面按视频宽高比在控件内居中显示，多余部分留黑（letterbox / pillarbox），
/// 目标矩形在每次绘制时按当前控件矩形计算，不依赖窗口尺寸变化通知。
class VideoPlayerControl : public Control {
	void* framedata = nullptr;
	HDC videoDC = NULL;
	SIZE videosize = { 0, 0 };
	HDC frameDC = NULL;
	HBITMAP frameBitmap = NULL;
	HGDIOBJ frameOldBitmap = NULL;
	BYTE* frameBits = nullptr;
	SIZE frameSize = { 0, 0 };
	bool EnsureFrameSurface(int width, int height);
	void ReleaseFrameSurface();
protected:
	virtual void Paint(IRenderContext* pRender, const UiRect& rcPaint) override;
public:
	VideoPlayerControl() = default;
	virtual ~VideoPlayerControl() { ReleaseFrameSurface(); }
	virtual std::wstring GetType() const override { return DUI_CTR_VIDEO_PLAYER; }
	void SetVideoDC(HDC videodc);
	void SetVideoSize(SIZE size);
	void SetVideoSize(LONG cx, LONG cy);
	HDC GetVideoDC();

	/// <summary>
	/// 计算画面在控件矩形内的目标矩形：保持视频宽高比、居中，多余部分留给背景（黑边）
	/// </summary>
	/// <param name="rcBox">控件矩形（窗口坐标）</param>
	/// <param name="videoSize">画面像素尺寸，任一维 <= 0 表示没有画面</param>
	/// <param name="rcDest">输出：画面目标矩形（窗口坐标）</param>
	/// <returns>true：计算成功；false：控件或画面尺寸无效，调用方不应绘制</returns>
	static bool CalcDestRect(const UiRect& rcBox, SIZE videoSize, UiRect& rcDest);
};
