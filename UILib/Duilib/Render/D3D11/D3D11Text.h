#ifndef UI_RENDER_D3D11_TEXT_H_
#define UI_RENDER_D3D11_TEXT_H_

#pragma once

#include <d3d11.h>
#include <dwrite.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ui
{

class D3D11Device;

/** One rasterized glyph inside a D3D11 alpha atlas. */
struct D3D11Glyph
{
	int page = -1;
	float u0 = 0.0f;
	float v0 = 0.0f;
	float u1 = 0.0f;
	float v1 = 0.0f;
	int offsetX = 0;
	int offsetY = 0;
	int width = 0;
	int height = 0;
};

struct D3D11TextChar
{
	wchar_t ch = 0;
	wchar_t low = 0; // low surrogate for a supplementary-plane cluster, otherwise 0
	float x = 0.0f;
};

struct D3D11TextLine
{
	std::vector<D3D11TextChar> chars;
	float width = 0.0f;
};

struct D3D11TextLayout
{
	std::vector<D3D11TextLine> lines;
	float width = 0.0f;
	float height = 0.0f;
	float lineHeight = 0.0f;
	float ascent = 0.0f;
	float descent = 0.0f;
	bool underline = false;
	bool strikeout = false;
};

/**
 * Glyph rasterizer and line breaker for the D3D11 backend.
 *
 * DirectWrite rasterizes glyph coverage for smooth edges. GDI supplies the
 * advances and line breaking, plus a small fixed tracking (about 1px) so
 * adjacent glyphs keep a little breathing room.
 */
class D3D11TextEngine
{
public:
	D3D11TextEngine();
	~D3D11TextEngine();

	bool Initialize();
	void Shutdown();

	/** Drops cached fonts and glyphs; called when the font table changes. */
	void Invalidate();

	/**
	 * Lays out text into lines.
	 * @param maxWidth wrap width in pixels; <= 0 disables wrapping.
	 * @param ellipsis apply end ellipsis to a line that does not fit.
	 */
	bool Layout(const std::wstring& text, HFONT font, UINT style, int maxWidth,
		bool ellipsis, bool lineLimit, D3D11TextLayout& layout);

	bool GetGlyph(HFONT font, wchar_t ch, wchar_t low, D3D11Glyph& glyph);

	ID3D11ShaderResourceView* AtlasView(int page) const;

private:
	struct FontEntry;
	struct AtlasPage;

	/** Cache key: everything Layout() depends on. */
	struct LayoutCacheKey
	{
		std::wstring text;
		HFONT font = NULL;
		UINT style = 0;
		int maxWidth = 0;
		bool ellipsis = false;
		bool lineLimit = false;

		bool operator==(const LayoutCacheKey& other) const
		{
			return font == other.font && style == other.style && maxWidth == other.maxWidth &&
				ellipsis == other.ellipsis && lineLimit == other.lineLimit && text == other.text;
		}
	};

	struct LayoutCacheKeyHash
	{
		size_t operator()(const LayoutCacheKey& key) const;
	};

	struct LayoutCacheEntry
	{
		D3D11TextLayout layout;
		uint64_t lastUsed = 0;
	};

	bool LayoutUncached(const std::wstring& text, HFONT font, UINT style, int maxWidth,
		bool ellipsis, bool lineLimit, D3D11TextLayout& layout);
	void ClearLayoutCache();

	FontEntry* GetFontEntry(HFONT font);
	void DestroyFontEntry(FontEntry* entry);
	void CheckResourceGeneration();
	bool MeasureString(const std::wstring& text, FontEntry& font, std::vector<int>& extents, int& width);
	bool RasterizeGlyph(FontEntry& font, wchar_t ch, wchar_t low, D3D11Glyph& glyph);
	bool RasterizeGlyphDWrite(FontEntry& font, wchar_t ch, wchar_t low, D3D11Glyph& glyph);
	bool AddGlyphCoverage(const BYTE* coverage, int width, int height,
		int offsetX, int offsetY, D3D11Glyph& glyph);
	bool EnsureCaptureSurface(int width, int height);
	AtlasPage* CreateAtlasPage();

private:
	HDC measureDc_ = NULL;
	HDC captureDc_ = NULL;
	HBITMAP captureBitmap_ = NULL;
	HGDIOBJ captureOldBitmap_ = NULL;
	BYTE* captureBits_ = NULL;
	int captureWidth_ = 0;
	int captureHeight_ = 0;

	IDWriteFactory* dwriteFactory_ = nullptr;
	IDWriteGdiInterop* dwriteGdiInterop_ = nullptr;

	std::unordered_map<HFONT, FontEntry*> fonts_;
	std::vector<AtlasPage*> pages_;
	unsigned int generation_ = 0;

	// Line layouts are pure functions of the key; a static UI re-lays out the
	// same text on every frame, so caching them removes the GDI measurement and
	// the per-line substring/vector churn from the paint path.
	std::unordered_map<LayoutCacheKey, LayoutCacheEntry, LayoutCacheKeyHash> layoutCache_;
	uint64_t layoutTick_ = 0;
};

} // namespace ui

#endif // UI_RENDER_D3D11_TEXT_H_
