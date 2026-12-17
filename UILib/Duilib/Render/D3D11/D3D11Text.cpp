#include "StdAfx.h"

#undef min
#undef max

#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Text.h"

#include <dwrite_1.h>
#include <d2d1.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#pragma comment(lib, "dwrite.lib")

namespace ui
{

namespace
{

constexpr int kAtlasSize = 1024;
constexpr int kGlyphPadding = 1;
constexpr size_t kMaxLayoutCacheEntries = 512;
// Upper bounds so long running sessions cannot grow the font table or the
// glyph atlas without limit. Caches are cleared in bulk when a bound is hit.
constexpr size_t kMaxFaces = 128;
constexpr size_t kMaxAtlasPages = 32;

std::wstring NormalizeText(const std::wstring& text)
{
	std::wstring result;
	result.reserve(text.size());
	for (size_t i = 0; i < text.size(); ++i)
	{
		wchar_t ch = text[i];
		if (ch == L'\r')
		{
			if (i + 1 < text.size() && text[i + 1] == L'\n')
				++i;
			result.push_back(L'\n');
		}
		else if (ch == L'\t')
		{
			result.append(4, L' ');
		}
		else
		{
			result.push_back(ch);
		}
	}
	return result;
}

} // namespace

struct D3D11TextEngine::AtlasPage
{
	ID3D11Texture2D* texture = nullptr;
	ID3D11ShaderResourceView* view = nullptr;
	int x = kGlyphPadding;
	int y = kGlyphPadding;
	int rowHeight = 0;
};

struct D3D11TextEngine::FontEntry
{
	IDWriteFontFace* face = nullptr;
	float emSize = 12.0f;
	// Structural identity used to deduplicate faces: DirectWrite may hand out
	// different IDWriteFontFace instances for the same font across layouts.
	UINT16 faceIndex = 0;
	UINT32 glyphCount = 0;
	DWRITE_FONT_SIMULATIONS simulations = DWRITE_FONT_SIMULATIONS_NONE;
	DWRITE_FONT_METRICS metrics{};
	float underlineOffset = 0.0f;
	float underlineThickness = 1.0f;
	float strikeoutOffset = 0.0f;
	float strikeoutThickness = 1.0f;
	std::unordered_map<uint16_t, D3D11Glyph> glyphs;
};

namespace
{

/** Collects glyph outline figures into flattened contours. */
class GlyphOutlineSink : public ID2D1SimplifiedGeometrySink
{
public:
	GlyphOutlineSink(std::vector<d3d11::Contour>& contours, float originX, float originY)
		: contours_(contours), originX_(originX), originY_(originY)
	{
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
	{
		if (!object)
			return E_INVALIDARG;
		if (riid == __uuidof(IUnknown) || riid == __uuidof(ID2D1SimplifiedGeometrySink))
		{
			*object = static_cast<ID2D1SimplifiedGeometrySink*>(this);
			AddRef();
			return S_OK;
		}
		*object = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		return ++refCount_;
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG count = --refCount_;
		if (count == 0)
			delete this;
		return count;
	}

	void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE) override {}
	void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}

	void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F startPoint,
		D2D1_FIGURE_BEGIN) override
	{
		contours_.push_back(d3d11::Contour());
		contours_.back().points.push_back(
			d3d11::Vec2(startPoint.x + originX_, startPoint.y + originY_));
	}

	void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* points, UINT32 pointsCount) override
	{
		if (contours_.empty() || !points)
			return;
		std::vector<d3d11::Vec2>& out = contours_.back().points;
		for (UINT32 i = 0; i < pointsCount; ++i)
		{
			out.push_back(d3d11::Vec2(points[i].x + originX_, points[i].y + originY_));
		}
	}

	void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* beziers,
		UINT32 beziersCount) override
	{
		if (contours_.empty() || !beziers)
			return;
		std::vector<d3d11::Vec2>& out = contours_.back().points;
		for (UINT32 i = 0; i < beziersCount; ++i)
		{
			if (out.empty())
				break;
			const d3d11::Vec2 p0 = out.back();
			const d3d11::Vec2 p1(beziers[i].point1.x + originX_, beziers[i].point1.y + originY_);
			const d3d11::Vec2 p2(beziers[i].point2.x + originX_, beziers[i].point2.y + originY_);
			const d3d11::Vec2 p3(beziers[i].point3.x + originX_, beziers[i].point3.y + originY_);
			d3d11::FlattenCubic(p0, p1, p2, p3, out);
		}
	}

	void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END figureEnd) override
	{
		if (contours_.empty())
			return;
		contours_.back().closed = figureEnd == D2D1_FIGURE_END_CLOSED;
	}

	HRESULT STDMETHODCALLTYPE Close() override
	{
		return S_OK;
	}

private:
	ULONG refCount_ = 1;
	std::vector<d3d11::Contour>& contours_;
	float originX_ = 0.0f;
	float originY_ = 0.0f;
};

} // namespace

/** Collects positioned glyphs from an IDWriteTextLayout. */
struct D3D11TextRunCollector : public IDWriteTextRenderer
{
	explicit D3D11TextRunCollector(D3D11TextEngine* engine, D3D11TextLayout* layout)
		: engine_(engine), layout_(layout)
	{
	}

	// IUnknown
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
	{
		if (!object)
			return E_INVALIDARG;
		if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextRenderer) ||
			riid == __uuidof(IDWritePixelSnapping))
		{
			*object = static_cast<IDWriteTextRenderer*>(this);
			AddRef();
			return S_OK;
		}
		*object = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		return ++refCount_;
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG count = --refCount_;
		if (count == 0)
			delete this;
		return count;
	}

	// IDWritePixelSnapping
	HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) override
	{
		if (!disabled)
			return E_INVALIDARG;
		*disabled = FALSE;
		return S_OK;
	}

	HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* transform) override
	{
		if (!transform)
			return E_INVALIDARG;
		transform->m11 = 1.0f; transform->m12 = 0.0f;
		transform->m21 = 0.0f; transform->m22 = 1.0f;
		transform->dx = 0.0f; transform->dy = 0.0f;
		return S_OK;
	}

	HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* pixelsPerDip) override
	{
		if (!pixelsPerDip)
			return E_INVALIDARG;
		*pixelsPerDip = 1.0f;
		return S_OK;
	}

	// IDWriteTextRenderer
	HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT baselineOriginX, FLOAT baselineOriginY,
		DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* glyphRun,
		const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override
	{
		if (!glyphRun || glyphRun->glyphCount == 0 || !glyphRun->fontFace)
			return S_OK;

		const int face = engine_->RegisterFace(glyphRun->fontFace, glyphRun->fontEmSize);
		if (face < 0)
			return S_OK;

		D3D11TextLine* line = nullptr;
		for (D3D11TextLine& candidate : layout_->lines)
		{
			if (std::fabs(candidate.baseline - baselineOriginY) < 0.5f)
			{
				line = &candidate;
				break;
			}
		}
		if (!line)
		{
			layout_->lines.push_back(D3D11TextLine());
			line = &layout_->lines.back();
			line->baseline = baselineOriginY;
		}

		DWRITE_FONT_METRICS metrics{};
		glyphRun->fontFace->GetMetrics(&metrics);
		const float scale = metrics.designUnitsPerEm > 0
			? glyphRun->fontEmSize / static_cast<float>(metrics.designUnitsPerEm)
			: 0.0f;

		float penX = baselineOriginX;
		for (UINT32 i = 0; i < glyphRun->glyphCount; ++i)
		{
			const uint16_t glyphIndex = glyphRun->glyphIndices[i];
			D3D11TextGlyph glyph;
			glyph.face = face;
			glyph.index = glyphIndex;
			glyph.x = penX;
			glyph.baseline = baselineOriginY;
			if (glyphRun->glyphOffsets)
			{
				// Combining marks and other positioned glyphs carry offsets
				// relative to the pen position; ascenderOffset is positive up.
				glyph.x += glyphRun->glyphOffsets[i].advanceOffset;
				glyph.baseline -= glyphRun->glyphOffsets[i].ascenderOffset;
			}

			float advance = 0.0f;
			if (glyphRun->glyphAdvances)
			{
				advance = glyphRun->glyphAdvances[i];
			}
			else
			{
				DWRITE_GLYPH_METRICS glyphMetrics{};
				if (SUCCEEDED(glyphRun->fontFace->GetDesignGlyphMetrics(&glyphIndex, 1,
					&glyphMetrics, FALSE)))
				{
					advance = static_cast<float>(glyphMetrics.advanceWidth) * scale;
				}
			}
			penX += advance;
			line->glyphs.push_back(glyph);
		}

		line->width = (std::max)(line->width, penX);
		layout_->width = (std::max)(layout_->width, penX);
		primaryFace_ = face;
		return S_OK;
	}

	HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT,
		const DWRITE_UNDERLINE*, IUnknown*) override
	{
		return S_OK;
	}

	HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT,
		const DWRITE_STRIKETHROUGH*, IUnknown*) override
	{
		return S_OK;
	}

	HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT,
		IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override
	{
		return S_OK;
	}

	int primaryFace_ = -1;

private:
	ULONG refCount_ = 1;
	D3D11TextEngine* engine_ = nullptr;
	D3D11TextLayout* layout_ = nullptr;
};

D3D11TextEngine::D3D11TextEngine() = default;

D3D11TextEngine::~D3D11TextEngine()
{
	Shutdown();
}

bool D3D11TextEngine::Initialize()
{
	if (dwriteFactory_)
		return true;

	IDWriteFactory* factory = nullptr;
	const HRESULT hr = ::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
		__uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&factory));
	if (FAILED(hr) || !factory)
		return false;

	dwriteFactory_ = factory;
	return true;
}

void D3D11TextEngine::DestroyFontEntry(FontEntry* entry)
{
	if (!entry)
		return;
	if (entry->face)
		entry->face->Release();
	delete entry;
}

void D3D11TextEngine::Shutdown()
{
	ClearLayoutCache();
	for (auto& entry : faces_)
		DestroyFontEntry(entry.release());
	faces_.clear();

	for (AtlasPage* page : pages_)
	{
		if (page->view)
			page->view->Release();
		if (page->texture)
			page->texture->Release();
		delete page;
	}
	pages_.clear();

	if (dwriteFactory_)
	{
		dwriteFactory_->Release();
		dwriteFactory_ = nullptr;
	}
}

void D3D11TextEngine::Invalidate()
{
	ClearLayoutCache();
	for (auto& entry : faces_)
		DestroyFontEntry(entry.release());
	faces_.clear();

	for (AtlasPage* page : pages_)
	{
		if (page->view)
			page->view->Release();
		if (page->texture)
			page->texture->Release();
		delete page;
	}
	pages_.clear();
}

void D3D11TextEngine::CheckResourceGeneration()
{
	const unsigned int current = GlobalManager::GetResourceGeneration();
	if (current == generation_)
		return;

	Invalidate();
	generation_ = current;
}

int D3D11TextEngine::RegisterFace(IDWriteFontFace* face, float emSize)
{
	if (!face)
		return -1;

	DWRITE_FONT_METRICS metrics{};
	face->GetMetrics(&metrics);
	const UINT16 faceIndex = face->GetIndex();
	const UINT32 glyphCount = face->GetGlyphCount();
	const DWRITE_FONT_SIMULATIONS simulations = face->GetSimulations();

	for (size_t i = 0; i < faces_.size(); ++i)
	{
		FontEntry* entry = faces_[i].get();
		if (std::fabs(entry->emSize - emSize) >= 0.01f)
			continue;
		if (entry->face == face)
			return static_cast<int>(i);
		// Same font re-created by DirectWrite for another layout: compare the
		// structural identity so glyphs and atlas entries are shared.
		if (entry->faceIndex == faceIndex && entry->glyphCount == glyphCount &&
			entry->simulations == simulations &&
			entry->metrics.designUnitsPerEm == metrics.designUnitsPerEm &&
			entry->metrics.ascent == metrics.ascent &&
			entry->metrics.descent == metrics.descent &&
			entry->metrics.capHeight == metrics.capHeight &&
			entry->metrics.xHeight == metrics.xHeight &&
			entry->metrics.underlinePosition == metrics.underlinePosition &&
			entry->metrics.strikethroughPosition == metrics.strikethroughPosition)
		{
			return static_cast<int>(i);
		}
	}

	FontEntry* entry = new FontEntry();
	entry->face = face;
	face->AddRef();
	entry->emSize = emSize;
	entry->faceIndex = faceIndex;
	entry->glyphCount = glyphCount;
	entry->simulations = simulations;
	entry->metrics = metrics;

	const float scale = metrics.designUnitsPerEm > 0
		? emSize / static_cast<float>(metrics.designUnitsPerEm)
		: 0.0f;
	entry->underlineOffset = static_cast<float>(metrics.underlinePosition) * scale;
	entry->underlineThickness = (std::max)(1.0f, static_cast<float>(metrics.underlineThickness) * scale);
	entry->strikeoutOffset = static_cast<float>(metrics.strikethroughPosition) * scale;
	entry->strikeoutThickness = (std::max)(1.0f, static_cast<float>(metrics.strikethroughThickness) * scale);

	faces_.push_back(std::unique_ptr<FontEntry>(entry));
	return static_cast<int>(faces_.size() - 1);
}

D3D11TextEngine::FontEntry* D3D11TextEngine::GetFontEntry(int face)
{
	if (face < 0 || face >= static_cast<int>(faces_.size()))
		return nullptr;
	return faces_[face].get();
}

bool D3D11TextEngine::LayoutCacheKey::operator==(const LayoutCacheKey& other) const
{
	return emSize == other.emSize && weight == other.weight && italic == other.italic &&
		underline == other.underline && strikeout == other.strikeout && style == other.style &&
		maxWidth == other.maxWidth && ellipsis == other.ellipsis && lineLimit == other.lineLimit &&
		text == other.text && family == other.family;
}

size_t D3D11TextEngine::LayoutCacheKeyHash::operator()(const LayoutCacheKey& key) const
{
	size_t hash = static_cast<size_t>(1469598103934665603ull);
	auto mix = [&hash](size_t value) {
		hash ^= value;
		hash *= static_cast<size_t>(1099511628211ull);
	};
	for (wchar_t ch : key.text)
		mix(static_cast<size_t>(ch));
	for (wchar_t ch : key.family)
		mix(static_cast<size_t>(ch));
	mix(static_cast<size_t>(key.emSize * 100.0f));
	mix(static_cast<size_t>(key.weight));
	mix(static_cast<size_t>(key.italic ? 1 : 2));
	mix(static_cast<size_t>(key.underline ? 3 : 4));
	mix(static_cast<size_t>(key.strikeout ? 5 : 6));
	mix(static_cast<size_t>(key.style));
	mix(static_cast<size_t>(key.maxWidth));
	mix(static_cast<size_t>(key.ellipsis ? 7 : 8));
	mix(static_cast<size_t>(key.lineLimit ? 9 : 10));
	return hash;
}

void D3D11TextEngine::ClearLayoutCache()
{
	layoutCache_.clear();
}

bool D3D11TextEngine::Layout(const std::wstring& text, const D3D11TextFormat& format, UINT style,
	int maxWidth, bool ellipsis, bool lineLimit, D3D11TextLayout& layout)
{
	// Resource invalidation happens here, before a layout starts, never in the
	// middle of drawing glyphs (GetGlyph no longer invalidates), so an active
	// draw call always finishes with a consistent face table and atlas.
	CheckResourceGeneration();
	if (faces_.size() >= kMaxFaces || pages_.size() >= kMaxAtlasPages)
		Invalidate();

	LayoutCacheKey key;
	key.text = text;
	key.family = format.family;
	key.emSize = format.emSize;
	key.weight = format.weight;
	key.italic = format.italic;
	key.underline = format.underline;
	key.strikeout = format.strikeout;
	key.style = style;
	key.maxWidth = maxWidth;
	key.ellipsis = ellipsis;
	key.lineLimit = lineLimit;

	auto found = layoutCache_.find(key);
	if (found != layoutCache_.end())
	{
		found->second.lastUsed = ++layoutTick_;
		layout = found->second.layout;
		return true;
	}

	if (!LayoutUncached(text, format, style, maxWidth, ellipsis, layout))
		return false;

	if (layoutCache_.size() >= kMaxLayoutCacheEntries)
	{
		// Evict the oldest quarter in one pass instead of scanning on every miss.
		const size_t evictCount = kMaxLayoutCacheEntries / 4;
		std::vector<uint64_t> ticks;
		ticks.reserve(layoutCache_.size());
		for (const auto& item : layoutCache_)
			ticks.push_back(item.second.lastUsed);
		std::nth_element(ticks.begin(), ticks.begin() + evictCount, ticks.end());
		const uint64_t threshold = ticks[evictCount];
		for (auto it = layoutCache_.begin(); it != layoutCache_.end();)
		{
			if (it->second.lastUsed <= threshold)
				it = layoutCache_.erase(it);
			else
				++it;
		}
	}

	LayoutCacheEntry entry;
	entry.layout = layout;
	entry.lastUsed = ++layoutTick_;
	layoutCache_.emplace(std::move(key), std::move(entry));
	return true;
}

bool D3D11TextEngine::LayoutUncached(const std::wstring& text, const D3D11TextFormat& format,
	UINT style, int maxWidth, bool ellipsis, D3D11TextLayout& layout)
{
	layout = D3D11TextLayout();
	layout.underline = format.underline;
	layout.strikeout = format.strikeout;

	if (!Initialize())
		return false;
	if (text.empty())
		return true;

	const bool singleLine = (style & DT_SINGLELINE) != 0;
	const std::wstring normalized = NormalizeText(text);

	// Some callers used to add the bold weight to the normal weight (1100),
	// which is not a valid DWRITE_FONT_WEIGHT and made CreateTextFormat fail.
	// Clamp here as well so user supplied weights can never hide text.
	int fontWeight = format.weight;
	if (fontWeight < 1)
		fontWeight = FW_NORMAL;
	if (fontWeight > 999)
		fontWeight = 999;

	IDWriteTextFormat* textFormat = nullptr;
	HRESULT hr = dwriteFactory_->CreateTextFormat(format.family.c_str(), nullptr,
		static_cast<DWRITE_FONT_WEIGHT>(fontWeight),
		format.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
		DWRITE_FONT_STRETCH_NORMAL, format.emSize, L"", &textFormat);
	if (FAILED(hr) || !textFormat)
		return false;

	textFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
	textFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

	const bool wrap = !singleLine && maxWidth > 0;
	textFormat->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);

	IDWriteTextLayout* textLayout = nullptr;
	const FLOAT layoutWidth = maxWidth > 0 ? static_cast<FLOAT>(maxWidth) : 1.0e6f;
	hr = dwriteFactory_->CreateTextLayout(normalized.c_str(), static_cast<UINT32>(normalized.size()),
		textFormat, layoutWidth, 1.0e6f, &textLayout);
	if (FAILED(hr) || !textLayout)
	{
		textFormat->Release();
		return false;
	}

	if (format.underline || format.strikeout)
	{
		DWRITE_TEXT_RANGE range = { 0, static_cast<UINT32>(normalized.size()) };
		if (format.underline)
			textLayout->SetUnderline(TRUE, range);
		if (format.strikeout)
			textLayout->SetStrikethrough(TRUE, range);
	}

	IDWriteInlineObject* ellipsisSign = nullptr;
	if (ellipsis && maxWidth > 0)
	{
		if (SUCCEEDED(dwriteFactory_->CreateEllipsisTrimmingSign(textFormat, &ellipsisSign)) && ellipsisSign)
		{
			DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
			textLayout->SetTrimming(&trimming, ellipsisSign);
		}
	}
	textFormat->Release();

	D3D11TextRunCollector collector(this, &layout);
	textLayout->Draw(nullptr, &collector, 0.0f, 0.0f);

	UINT32 lineCount = 0;
	textLayout->GetLineMetrics(nullptr, 0, &lineCount);
	std::vector<DWRITE_LINE_METRICS> lineMetrics(lineCount);
	if (lineCount > 0)
		textLayout->GetLineMetrics(lineMetrics.data(), lineCount, &lineCount);

	float height = 0.0f;
	float lineHeight = 0.0f;
	for (UINT32 i = 0; i < lineCount; ++i)
	{
		height += lineMetrics[i].height;
		lineHeight = (std::max)(lineHeight, lineMetrics[i].height);
		if (i == 0)
		{
			layout.ascent = lineMetrics[i].baseline;
			layout.descent = lineMetrics[i].height - lineMetrics[i].baseline;
		}
	}
	layout.height = height;
	layout.lineHeight = lineHeight;

	if (collector.primaryFace_ >= 0 && collector.primaryFace_ < static_cast<int>(faces_.size()))
	{
		const FontEntry* entry = faces_[collector.primaryFace_].get();
		layout.underlineOffset = -entry->underlineOffset;
		layout.underlineThickness = entry->underlineThickness;
		layout.strikeoutOffset = -entry->strikeoutOffset;
		layout.strikeoutThickness = entry->strikeoutThickness;
	}

	if (ellipsisSign)
		ellipsisSign->Release();
	textLayout->Release();
	return true;
}

bool D3D11TextEngine::AppendGlyphOutline(int face, uint16_t glyphIndex, float originX,
	float baselineY, std::vector<d3d11::Contour>& contours)
{
	FontEntry* entry = GetFontEntry(face);
	if (!entry || !entry->face || glyphIndex == 0)
		return false;

	DWRITE_GLYPH_RUN run{};
	run.fontFace = entry->face;
	run.fontEmSize = entry->emSize;
	run.glyphCount = 1;
	run.glyphIndices = &glyphIndex;
	run.glyphAdvances = nullptr;
	run.glyphOffsets = nullptr;
	run.isSideways = FALSE;
	run.bidiLevel = 0;

	GlyphOutlineSink* sink = new GlyphOutlineSink(contours, originX, baselineY);
	const HRESULT hr = entry->face->GetGlyphRunOutline(entry->emSize, &glyphIndex,
		nullptr, nullptr, 1, FALSE, FALSE, sink);
	sink->Release();
	return SUCCEEDED(hr);
}

bool D3D11TextEngine::RasterizeGlyph(FontEntry& font, uint16_t glyphIndex, D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();
	if (glyphIndex == 0 || !font.face)
		return true;

	DWRITE_GLYPH_RUN run{};
	run.fontFace = font.face;
	run.fontEmSize = font.emSize;
	run.glyphCount = 1;
	run.glyphIndices = &glyphIndex;
	run.glyphAdvances = nullptr;
	run.glyphOffsets = nullptr;
	run.isSideways = FALSE;
	run.bidiLevel = 0;

	IDWriteGlyphRunAnalysis* analysis = nullptr;
	HRESULT hr = dwriteFactory_->CreateGlyphRunAnalysis(&run, 1.0f, nullptr,
		DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL,
		0.0f, 0.0f, &analysis);
	if (FAILED(hr) || !analysis)
		return false;

	RECT bounds{};
	hr = analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds);
	if (FAILED(hr) || bounds.right <= bounds.left || bounds.bottom <= bounds.top)
	{
		analysis->Release();
		return FAILED(hr) ? false : true;
	}

	const int width = bounds.right - bounds.left;
	const int height = bounds.bottom - bounds.top;
	if (width <= 0 || height <= 0 || width > 4096 || height > 4096)
	{
		analysis->Release();
		return false;
	}

	std::vector<BYTE> texture(static_cast<size_t>(width) * height * 4, 0);
	hr = analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds,
		texture.data(), static_cast<UINT32>(texture.size()));
	analysis->Release();
	if (FAILED(hr))
		return false;

	std::vector<BYTE> coverage(static_cast<size_t>(width) * height, 0);
	for (int i = 0; i < width * height; ++i)
	{
		const BYTE* pixel = texture.data() + static_cast<size_t>(i) * 3;
		coverage[i] = static_cast<BYTE>((pixel[0] + pixel[1] + pixel[2] + 1) / 3);
	}

	return AddGlyphCoverage(coverage.data(), width, height, bounds.left, bounds.top, glyph);
}

bool D3D11TextEngine::GetGlyph(int face, uint16_t glyphIndex, D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();
	// Do not check the resource generation here: invalidating the atlas while
	// DrawText is walking its glyph batches would drop the remaining glyphs of
	// the current frame. Layout() performs the check before a layout starts.
	FontEntry* entry = GetFontEntry(face);
	if (!entry)
		return false;

	auto found = entry->glyphs.find(glyphIndex);
	if (found != entry->glyphs.end())
	{
		glyph = found->second;
		return true;
	}

	if (!RasterizeGlyph(*entry, glyphIndex, glyph))
		return false;

	entry->glyphs[glyphIndex] = glyph;
	return true;
}

bool D3D11TextEngine::AddGlyphCoverage(const BYTE* coverage, int width, int height,
	int offsetX, int offsetY, D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();
	if (!coverage || width <= 0 || height <= 0)
		return true;

	AtlasPage* page = pages_.empty() ? nullptr : pages_.back();
	if (!page)
		page = CreateAtlasPage();
	if (!page)
		return false;

	if (width > kAtlasSize - 2 * kGlyphPadding || height > kAtlasSize - 2 * kGlyphPadding)
		return false;

	if (page->x + width + kGlyphPadding > kAtlasSize)
	{
		page->x = kGlyphPadding;
		page->y += page->rowHeight + kGlyphPadding;
		page->rowHeight = 0;
	}
	if (page->y + height + kGlyphPadding > kAtlasSize)
	{
		if (pages_.size() >= kMaxAtlasPages)
			return false;
		page = CreateAtlasPage();
		if (!page)
			return false;
	}

	const int boxLeft = (std::min)(page->x, kAtlasSize - width);
	const int boxTop = (std::min)(page->y, kAtlasSize - height);
	if (boxLeft < kGlyphPadding || boxTop < kGlyphPadding)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	D3D11_BOX box{};
	box.left = static_cast<UINT>(boxLeft);
	box.top = static_cast<UINT>(boxTop);
	box.front = 0;
	box.right = static_cast<UINT>(boxLeft + width);
	box.bottom = static_cast<UINT>(boxTop + height);
	box.back = 1;
	context->UpdateSubresource(page->texture, 0, &box, coverage, static_cast<UINT>(width), 0);

	glyph.page = static_cast<int>(pages_.size() - 1);
	glyph.u0 = static_cast<float>(boxLeft) / kAtlasSize;
	glyph.v0 = static_cast<float>(boxTop) / kAtlasSize;
	glyph.u1 = static_cast<float>(boxLeft + width) / kAtlasSize;
	glyph.v1 = static_cast<float>(boxTop + height) / kAtlasSize;
	glyph.offsetX = offsetX;
	glyph.offsetY = offsetY;
	glyph.width = width;
	glyph.height = height;

	page->x = boxLeft + width + kGlyphPadding;
	page->rowHeight = (std::max)(page->rowHeight, height);
	return true;
}

D3D11TextEngine::AtlasPage* D3D11TextEngine::CreateAtlasPage()
{
	D3D11Device& device = D3D11Device::Instance();
	if (!device.IsReady())
		return nullptr;

	AtlasPage* page = new AtlasPage();

	D3D11_TEXTURE2D_DESC description{};
	description.Width = kAtlasSize;
	description.Height = kAtlasSize;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_R8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	std::vector<BYTE> zero(static_cast<size_t>(kAtlasSize) * kAtlasSize, 0);
	D3D11_SUBRESOURCE_DATA initial{};
	initial.pSysMem = zero.data();
	initial.SysMemPitch = kAtlasSize;

	HRESULT hr = device.Device()->CreateTexture2D(&description, &initial, &page->texture);
	if (FAILED(hr))
	{
		delete page;
		return nullptr;
	}

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
	viewDescription.Format = description.Format;
	viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDescription.Texture2D.MipLevels = 1;
	hr = device.Device()->CreateShaderResourceView(page->texture, &viewDescription, &page->view);
	if (FAILED(hr))
	{
		page->texture->Release();
		delete page;
		return nullptr;
	}

	pages_.push_back(page);
	return page;
}

ID3D11ShaderResourceView* D3D11TextEngine::AtlasView(int page) const
{
	if (page < 0 || page >= static_cast<int>(pages_.size()))
		return nullptr;
	return pages_[page]->view;
}

} // namespace ui
