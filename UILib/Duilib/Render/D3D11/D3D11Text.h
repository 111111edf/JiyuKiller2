#ifndef UI_RENDER_D3D11_TEXT_H_
#define UI_RENDER_D3D11_TEXT_H_

#pragma once

#include <d3d11.h>
#include <dwrite.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "Render/D3D11/D3D11Geometry.h"

namespace ui
{

class D3D11Device;
struct D3D11TextRunCollector;

/** Backend independent font description resolved by the context. */
struct D3D11TextFormat
{
	std::wstring family;
	float emSize = 12.0f;
	int weight = 400;
	bool italic = false;
	bool underline = false;
	bool strikeout = false;
};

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

/** One positioned glyph. Coordinates are relative to the text layout origin. */
struct D3D11TextGlyph
{
	int face = -1;
	uint16_t index = 0;
	float x = 0.0f;
	float baseline = 0.0f;
};

struct D3D11TextLine
{
	std::vector<D3D11TextGlyph> glyphs;
	float width = 0.0f;
	float baseline = 0.0f;
};

struct D3D11TextLayout
{
	std::vector<D3D11TextLine> lines;
	float width = 0.0f;
	float height = 0.0f;
	float lineHeight = 0.0f;
	float ascent = 0.0f;
	float descent = 0.0f;
	float underlineOffset = 0.0f;
	float underlineThickness = 1.0f;
	float strikeoutOffset = 0.0f;
	float strikeoutThickness = 1.0f;
	bool underline = false;
	bool strikeout = false;
};

/**
 * Text layout and glyph rasterizer for the D3D11 backend.
 *
 * Layout, font fallback, wrapping, trimming and measurement are all done by
 * DirectWrite; the alpha atlas is filled from IDWriteGlyphRunAnalysis. No platform
 * font API is involved.
 */
class D3D11TextEngine
{
public:
	D3D11TextEngine();
	~D3D11TextEngine();

	bool Initialize();
	void Shutdown();

	/** Drops cached fonts, formats and glyphs; called when fonts change. */
	void Invalidate();

	/**
	 * Lays out text into positioned glyphs.
	 * @param maxWidth wrap/trim width in pixels; <= 0 disables wrapping.
	 * @param ellipsis apply end ellipsis when the text does not fit.
	 */
	bool Layout(const std::wstring& text, const D3D11TextFormat& format, UINT style,
		int maxWidth, bool ellipsis, bool lineLimit, D3D11TextLayout& layout);

	bool GetGlyph(int face, uint16_t glyphIndex, D3D11Glyph& glyph);

	/**
	 * Appends the outline of one glyph (filled text) to contours. The outline
	 * is placed at (originX, baselineY) in device pixels.
	 */
	bool AppendGlyphOutline(int face, uint16_t glyphIndex, float originX, float baselineY,
		std::vector<d3d11::Contour>& contours);

	ID3D11ShaderResourceView* AtlasView(int page) const;

private:
	friend struct D3D11TextRunCollector;

	struct FontEntry;
	struct AtlasPage;

	/** Cache key: everything Layout() depends on. */
	struct LayoutCacheKey
	{
		std::wstring text;
		std::wstring family;
		float emSize = 0.0f;
		int weight = 0;
		bool italic = false;
		bool underline = false;
		bool strikeout = false;
		UINT style = 0;
		int maxWidth = 0;
		bool ellipsis = false;
		bool lineLimit = false;

		bool operator==(const LayoutCacheKey& other) const;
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

	bool LayoutUncached(const std::wstring& text, const D3D11TextFormat& format, UINT style,
		int maxWidth, bool ellipsis, D3D11TextLayout& layout);
	void ClearLayoutCache();
	void CheckResourceGeneration();

	int RegisterFace(IDWriteFontFace* face, float emSize);
	FontEntry* GetFontEntry(int face);
	void DestroyFontEntry(FontEntry* entry);
	bool RasterizeGlyph(FontEntry& font, uint16_t glyphIndex, D3D11Glyph& glyph);
	bool AddGlyphCoverage(const BYTE* coverage, int width, int height,
		int offsetX, int offsetY, D3D11Glyph& glyph);
	AtlasPage* CreateAtlasPage();

private:
	IDWriteFactory* dwriteFactory_ = nullptr;
	std::vector<std::unique_ptr<FontEntry>> faces_;

	std::vector<AtlasPage*> pages_;
	unsigned int generation_ = 0;

	std::unordered_map<LayoutCacheKey, LayoutCacheEntry, LayoutCacheKeyHash> layoutCache_;
	uint64_t layoutTick_ = 0;
};

} // namespace ui

#endif // UI_RENDER_D3D11_TEXT_H_
