#include "CustomVideoPlayer.h"
void VideoPlayerControl::Paint(IRenderContext* pRender, const UiRect& rcPaint) {
    if (!videoDC) return;
    Control::Paint(pRender, rcPaint);
    pRender->StretchBlt(m_rcItem.left, m_rcItem.top, m_rcItem.GetWidth(), m_rcItem.GetHeight(), videoDC, 0, 0, videosize.cx, videosize.cy);
}
void VideoPlayerControl::SetVideoDC(HDC videodc) {
    videoDC = videodc;
}
void VideoPlayerControl::SetVideoSize(SIZE size) {
    videosize = size;
}
void VideoPlayerControl::SetVideoSize(LONG cx, LONG cy) {
    videosize = { cx, cy };
}
HDC VideoPlayerControl::GetVideoDC() {
    return videoDC;
}
