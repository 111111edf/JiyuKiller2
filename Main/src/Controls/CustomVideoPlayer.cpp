#include "CustomVideoPlayer.h"

void VideoPlayerControl::Paint(IRenderContext* pRender, const UiRect& rcPaint) {
    // 先画控件背景：没有画面、以及保持宽高比留下的黑边，都由这层背景呈现
    Control::Paint(pRender, rcPaint);
    if (!videoDC) return;

    UiRect rcDest;
    if (!CalcDestRect(m_rcItem, videosize, rcDest)) return;
    pRender->StretchBlt(rcDest.left, rcDest.top, rcDest.GetWidth(), rcDest.GetHeight(), videoDC, 0, 0, videosize.cx, videosize.cy);
}

bool VideoPlayerControl::CalcDestRect(const UiRect& rcBox, SIZE videoSize, UiRect& rcDest) {
    const int boxWidth = rcBox.GetWidth();
    const int boxHeight = rcBox.GetHeight();
    if (boxWidth <= 0 || boxHeight <= 0) return false;
    if (videoSize.cx <= 0 || videoSize.cy <= 0) return false;

    // 以控件矩形为上限，按视频宽高比缩放：先按宽度铺满，超出高度时再按高度铺满
    const double videoAspect = static_cast<double>(videoSize.cx) / videoSize.cy;
    int destWidth = boxWidth;
    int destHeight = static_cast<int>(boxWidth / videoAspect + 0.5);
    if (destHeight > boxHeight) {
        destHeight = boxHeight;
        destWidth = static_cast<int>(boxHeight * videoAspect + 0.5);
    }
    // 四舍五入可能越界，钳制到控件矩形内；极窄控件里可能舍入成 0，至少保留 1px，避免整块黑
    if (destWidth > boxWidth) destWidth = boxWidth;
    if (destHeight > boxHeight) destHeight = boxHeight;
    if (destWidth < 1) destWidth = 1;
    if (destHeight < 1) destHeight = 1;

    const int left = rcBox.left + (boxWidth - destWidth) / 2;
    const int top = rcBox.top + (boxHeight - destHeight) / 2;
    rcDest = UiRect(left, top, left + destWidth, top + destHeight);
    return true;
}

void VideoPlayerControl::SetVideoDC(HDC videodc) {
    if (videoDC == videodc) return;
    videoDC = videodc;
    Invalidate();
}

void VideoPlayerControl::SetVideoSize(SIZE size) {
    if (videosize.cx == size.cx && videosize.cy == size.cy) return;
    videosize = size;
    Invalidate();
}

void VideoPlayerControl::SetVideoSize(LONG cx, LONG cy) {
    SetVideoSize(SIZE{ cx, cy });
}

HDC VideoPlayerControl::GetVideoDC() {
    return videoDC;
}
