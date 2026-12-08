#ifndef UI_RENDER_CLIP_H_
#define UI_RENDER_CLIP_H_

#pragma once

namespace ui
{

/** GDI region based clip stack for the GDI+ backend. */
class GdiClip
{
public:
	GdiClip();
	~GdiClip();

	void CreateClip(HDC hDC, UiRect rc);
	void CreateRoundClip(HDC hDC, UiRect rc, int width, int height);
	void ClearClip(HDC hDC);
};

} // namespace ui

#endif // UI_RENDER_CLIP_H_
