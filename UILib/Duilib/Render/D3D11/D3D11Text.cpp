#include "StdAfx.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Text.h"

#include <algorithm>
#include <cstring>

#pragma comment(lib, "dwrite.lib")

namespace ui
{

namespace
{

constexpr int kAtlasSize = 1024;
constexpr int kGlyphPadding = 1;
constexpr int kLetterSpacing = 0;

bool IsCjk(wchar_t ch)
{
	return (ch >= 0x2E80 && ch <= 0x9FFF) ||
		(ch >= 0xAC00 && ch <= 0xD7AF) ||
		(ch >= 0xF900 && ch <= 0xFAFF) ||
		(ch >= 0xFF00 && ch <= 0xFFEF);
}

bool IsHighSurrogate(wchar_t ch)
{
	return ch >= 0xD800 && ch <= 0xDBFF;
}

bool IsLowSurrogate(wchar_t ch)
{
	return ch >= 0xDC00 && ch <= 0xDFFF;
}

uint64_t MakeGlyphKey(wchar_t ch, wchar_t low)
{
	if (low != 0)
	{
		return 0x100000000ull |
			(static_cast<uint64_t>(static_cast<uint16_t>(ch)) << 16) |
			static_cast<uint64_t>(static_cast<uint16_t>(low));
	}
	return static_cast<uint64_t>(static_cast<uint16_t>(ch));
}

void AppendLineChars(D3D11TextLine& textLine, const std::wstring& line, const std::vector<int>& extents)
{
	size_t i = 0;
	while (i < line.size())
	{
		wchar_t ch = line[i];
		wchar_t low = 0;
		if (IsHighSurrogate(ch) && i + 1 < line.size() && IsLowSurrogate(line[i + 1]))
			low = line[i + 1];

		float x = 0.0f;
		if (i > 0 && !extents.empty())
			x = static_cast<float>(extents[std::min(i - 1, extents.size() - 1)]);

		D3D11TextChar character;
		character.ch = ch;
		character.low = low;
		character.x = x;
		textLine.chars.push_back(character);

		i += low != 0 ? 2 : 1;
	}
}

/** Prevents a line break or ellipsis cut between a surrogate pair. */
void AvoidSurrogateSplit(const std::wstring& text, int& index)
{
	if (index > 0 && index < static_cast<int>(text.size()) &&
		IsHighSurrogate(text[static_cast<size_t>(index - 1)]) &&
		IsLowSurrogate(text[static_cast<size_t>(index)]))
	{
		if (index >= 2)
			--index;
		else
			index = 2;
	}
}

bool IsLineBreakOpportunity(wchar_t ch)
{
	return ch == L' ' || ch == L'\t' || ch == L'-';
}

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
	HFONT source = NULL;
	HFONT raster = NULL;
	LOGFONTW logFont{};
	TEXTMETRICW metrics{};
	int lineHeight = 16;
	int ascent = 12;
	int descent = 4;
	bool underline = false;
	bool strikeout = false;
	IDWriteFontFace* dwriteFace = nullptr;
	float dwriteEmSize = 0.0f;
	std::unordered_map<uint64_t, D3D11Glyph> glyphs;
};

D3D11TextEngine::D3D11TextEngine() = default;

D3D11TextEngine::~D3D11TextEngine()
{
	Shutdown();
}

bool D3D11TextEngine::Initialize()
{
	if (measureDc_ && captureDc_)
		return true;

	measureDc_ = ::CreateCompatibleDC(NULL);
	captureDc_ = ::CreateCompatibleDC(NULL);
	if (!measureDc_ || !captureDc_)
	{
		Shutdown();
		return false;
	}

	if (!dwriteFactory_)
	{
		IDWriteFactory* factory = nullptr;
		HRESULT hr = ::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
			__uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&factory));
		if (SUCCEEDED(hr) && factory)
		{
			IDWriteGdiInterop* gdiInterop = nullptr;
			hr = factory->GetGdiInterop(&gdiInterop);
			if (SUCCEEDED(hr) && gdiInterop)
			{
				dwriteFactory_ = factory;
				dwriteGdiInterop_ = gdiInterop;
			}
			else
			{
				factory->Release();
			}
		}
	}

	return true;
}

void D3D11TextEngine::DestroyFontEntry(FontEntry* entry)
{
	if (!entry)
		return;

	if (entry->dwriteFace)
		entry->dwriteFace->Release();
	if (entry->raster && entry->raster != entry->source)
		::DeleteObject(entry->raster);
	delete entry;
}

void D3D11TextEngine::Shutdown()
{
	for (auto& item : fonts_)
		DestroyFontEntry(item.second);
	fonts_.clear();

	for (AtlasPage* page : pages_)
	{
		if (page->view)
			page->view->Release();
		if (page->texture)
			page->texture->Release();
		delete page;
	}
	pages_.clear();

	if (dwriteGdiInterop_)
	{
		dwriteGdiInterop_->Release();
		dwriteGdiInterop_ = nullptr;
	}
	if (dwriteFactory_)
	{
		dwriteFactory_->Release();
		dwriteFactory_ = nullptr;
	}

	if (captureDc_)
	{
		if (captureOldBitmap_)
			::SelectObject(captureDc_, captureOldBitmap_);
		if (captureBitmap_)
			::DeleteObject(captureBitmap_);
		::DeleteDC(captureDc_);
	}
	captureDc_ = NULL;
	captureOldBitmap_ = NULL;
	captureBitmap_ = NULL;
	captureBits_ = nullptr;
	captureWidth_ = 0;
	captureHeight_ = 0;

	if (measureDc_)
		::DeleteDC(measureDc_);
	measureDc_ = NULL;
}

void D3D11TextEngine::Invalidate()
{
	// Layouts depend on the GDI metrics of the fonts that are about to be
	// destroyed.
	ClearLayoutCache();

	for (auto& item : fonts_)
		DestroyFontEntry(item.second);
	fonts_.clear();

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
	unsigned int current = GlobalManager::GetResourceGeneration();
	if (current == generation_)
		return;

	Invalidate();
	generation_ = current;
}

D3D11TextEngine::FontEntry* D3D11TextEngine::GetFontEntry(HFONT font)
{
	if (!Initialize())
		return nullptr;

	CheckResourceGeneration();

	if (!font)
		font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

	LOGFONTW logFont{};
	if (!font || ::GetObjectW(font, sizeof(logFont), &logFont) == 0)
	{
		font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
		if (!font || ::GetObjectW(font, sizeof(logFont), &logFont) == 0)
			return nullptr;
	}

	auto existing = fonts_.find(font);
	if (existing != fonts_.end())
	{
		FontEntry* entry = existing->second;
		if (std::memcmp(&entry->logFont, &logFont, sizeof(LOGFONTW)) == 0)
			return entry;
		// The handle was reused for a different logical font; rebuild it and drop
		// the layouts measured with the old one.
		DestroyFontEntry(entry);
		fonts_.erase(existing);
		ClearLayoutCache();
	}

	FontEntry* entry = new FontEntry();
	entry->source = font;
	entry->logFont = logFont;
	entry->underline = logFont.lfUnderline != FALSE;
	entry->strikeout = logFont.lfStrikeOut != FALSE;

	LOGFONTW rasterLogFont = logFont;
	rasterLogFont.lfQuality = ANTIALIASED_QUALITY;
	entry->raster = ::CreateFontIndirectW(&rasterLogFont);
	if (!entry->raster)
		entry->raster = font;

	HGDIOBJ oldFont = ::SelectObject(measureDc_, font);
	if (oldFont)
	{
		::GetTextMetricsW(measureDc_, &entry->metrics);

		if (dwriteGdiInterop_)
		{
			IDWriteFontFace* face = nullptr;
			if (SUCCEEDED(dwriteGdiInterop_->CreateFontFaceFromHdc(measureDc_, &face)) && face)
			{
				DWRITE_FONT_METRICS fontMetrics{};
				face->GetMetrics(&fontMetrics);
				const UINT designUnits = fontMetrics.designUnitsPerEm;
				const UINT verticalUnits = fontMetrics.ascent + fontMetrics.descent;
				if (designUnits > 0 && verticalUnits > 0 && entry->metrics.tmHeight > 0)
				{
					// GDI lfHeight < 0 is the character (em) height, which is
					// exactly DWrite's fontEmSize. Using tmHeight here made every
					// glyph ~6% wider than the GDI advance and closed up spacing.
					float emSize = 0.0f;
					if (entry->logFont.lfHeight < 0)
						emSize = static_cast<float>(-entry->logFont.lfHeight);
					else if (entry->logFont.lfHeight > 0)
						emSize = static_cast<float>(entry->logFont.lfHeight - entry->metrics.tmInternalLeading);
					else
						emSize = static_cast<float>(entry->metrics.tmHeight - entry->metrics.tmInternalLeading);

					if (emSize > 0.0f)
					{
						entry->dwriteFace = face;
						entry->dwriteEmSize = emSize;
					}
					else
					{
						face->Release();
					}
				}
				else
				{
					face->Release();
				}
			}
		}

		::SelectObject(measureDc_, oldFont);
	}

	if (entry->metrics.tmHeight <= 0)
		entry->metrics.tmHeight = 16;
	if (entry->metrics.tmAscent <= 0)
		entry->metrics.tmAscent = entry->metrics.tmHeight * 3 / 4;
	if (entry->metrics.tmDescent <= 0)
		entry->metrics.tmDescent = entry->metrics.tmHeight - entry->metrics.tmAscent;

	entry->lineHeight = entry->metrics.tmHeight + entry->metrics.tmExternalLeading;
	entry->ascent = entry->metrics.tmAscent;
	entry->descent = entry->metrics.tmDescent;

	fonts_[font] = entry;
	return entry;
}

bool D3D11TextEngine::MeasureString(const std::wstring& text, FontEntry& font,
	std::vector<int>& extents, int& width)
{
	extents.clear();
	width = 0;
	if (text.empty())
		return true;

	HGDIOBJ oldFont = ::SelectObject(measureDc_, font.source);
	if (!oldFont)
		return false;

	std::vector<int> dx(text.size(), 0);
	SIZE size{};
	int fit = 0;
	BOOL ok = ::GetTextExtentExPointW(measureDc_, text.c_str(), static_cast<int>(text.size()),
		INT_MAX, &fit, dx.data(), &size);
	::SelectObject(measureDc_, oldFont);

	if (!ok || (fit <= 0 && !text.empty()))
	{
		// Fallback for fonts/strings that GetTextExtentExPoint rejects.
		int cumulative = 0;
		extents.resize(text.size());
		HGDIOBJ restore = ::SelectObject(measureDc_, font.source);
		for (size_t i = 0; i < text.size(); ++i)
		{
			int charWidth = 0;
			if (!::GetCharWidth32W(measureDc_, text[i], text[i], &charWidth))
				charWidth = font.metrics.tmAveCharWidth;
			cumulative += charWidth;
			if (i > 0)
				cumulative += kLetterSpacing;
			extents[i] = cumulative;
		}
		::SelectObject(measureDc_, restore);
		width = cumulative;
		return true;
	}

	extents.assign(dx.begin(), dx.begin() + static_cast<size_t>(fit));
	for (size_t i = 1; i < extents.size(); ++i)
		extents[i] += static_cast<int>(i) * kLetterSpacing;

	if (extents.empty())
	{
		width = 0;
		return true;
	}

	width = extents.back();
	return true;
}

namespace
{
constexpr size_t kMaxLayoutCacheEntries = 512;
}

size_t D3D11TextEngine::LayoutCacheKeyHash::operator()(const LayoutCacheKey& key) const
{
	// FNV-1a over the text plus the scalar fields.
	size_t hash = static_cast<size_t>(1469598103934665603ull);
	auto mix = [&hash](size_t value) {
		hash ^= value;
		hash *= static_cast<size_t>(1099511628211ull);
	};
	for (wchar_t ch : key.text)
		mix(static_cast<size_t>(ch));
	mix(reinterpret_cast<size_t>(key.font));
	mix(static_cast<size_t>(key.style));
	mix(static_cast<size_t>(key.maxWidth));
	mix(static_cast<size_t>(key.ellipsis ? 1 : 2));
	mix(static_cast<size_t>(key.lineLimit ? 3 : 4));
	return hash;
}

void D3D11TextEngine::ClearLayoutCache()
{
	layoutCache_.clear();
}

bool D3D11TextEngine::Layout(const std::wstring& text, HFONT font, UINT style, int maxWidth,
	bool ellipsis, bool lineLimit, D3D11TextLayout& layout)
{
	LayoutCacheKey key;
	key.text = text;
	key.font = font;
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

	if (!LayoutUncached(text, font, style, maxWidth, ellipsis, lineLimit, layout))
		return false;

	if (layoutCache_.size() >= kMaxLayoutCacheEntries)
	{
		// Evict the oldest quarter in one pass instead of scanning the whole map
		// on every miss: an animation that re-lays out changing text would
		// otherwise pay O(n) per frame on top of the layout itself.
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

bool D3D11TextEngine::LayoutUncached(const std::wstring& text, HFONT font, UINT style, int maxWidth,
	bool ellipsis, bool lineLimit, D3D11TextLayout& layout)
{
	layout = D3D11TextLayout();

	FontEntry* entry = GetFontEntry(font);
	if (!entry)
		return false;

	layout.lineHeight = static_cast<float>(entry->lineHeight);
	layout.ascent = static_cast<float>(entry->ascent);
	layout.descent = static_cast<float>(entry->descent);
	layout.underline = entry->underline;
	layout.strikeout = entry->strikeout;

	const bool singleLine = (style & DT_SINGLELINE) != 0;
	const std::wstring normalized = NormalizeText(text);

	if (normalized.empty())
	{
		layout.width = 0.0f;
		layout.height = 0.0f;
		return true;
	}

	std::vector<std::wstring> paragraphs;
	size_t start = 0;
	while (true)
	{
		size_t newline = normalized.find(L'\n', start);
		if (newline == std::wstring::npos)
		{
			paragraphs.push_back(normalized.substr(start));
			break;
		}
		paragraphs.push_back(normalized.substr(start, newline - start));
		start = newline + 1;
	}

	auto addMeasuredLine = [this, entry, &layout](const std::wstring& line) {
		D3D11TextLine textLine;
		std::vector<int> extents;
		int width = 0;
		MeasureString(line, *entry, extents, width);
		textLine.width = static_cast<float>(width);
		AppendLineChars(textLine, line, extents);
		layout.width = std::max(layout.width, textLine.width);
		layout.lines.push_back(textLine);
	};

	auto addEllipsisLine = [this, entry, &layout, maxWidth](const std::wstring& line) {
		const std::wstring suffix = L"...";
		std::vector<int> extents;
		int fullWidth = 0;
		MeasureString(line, *entry, extents, fullWidth);
		if (fullWidth <= maxWidth)
		{
			D3D11TextLine textLine;
			textLine.width = static_cast<float>(fullWidth);
			AppendLineChars(textLine, line, extents);
			layout.width = std::max(layout.width, textLine.width);
			layout.lines.push_back(textLine);
			return;
		}

		for (int keep = static_cast<int>(line.size()); keep >= 0; --keep)
		{
			int safeKeep = keep;
			AvoidSurrogateSplit(line, safeKeep);
			std::wstring candidate = line.substr(0, static_cast<size_t>(safeKeep)) + suffix;
			std::vector<int> candidateExtents;
			int candidateWidth = 0;
			MeasureString(candidate, *entry, candidateExtents, candidateWidth);
			if (candidateWidth <= maxWidth || keep == 0)
			{
				D3D11TextLine textLine;
				textLine.width = static_cast<float>(candidateWidth);
				AppendLineChars(textLine, candidate, candidateExtents);
				layout.width = std::max(layout.width, textLine.width);
				layout.lines.push_back(textLine);
				return;
			}
		}
	};

	for (const std::wstring& paragraph : paragraphs)
	{
		if (singleLine)
		{
			if (ellipsis)
				addEllipsisLine(paragraph);
			else
				addMeasuredLine(paragraph);
			continue;
		}

		if (maxWidth <= 0)
		{
			if (ellipsis)
				addEllipsisLine(paragraph);
			else
				addMeasuredLine(paragraph);
			continue;
		}

		size_t position = 0;
		if (paragraph.empty())
		{
			addMeasuredLine(paragraph);
			continue;
		}

		while (position < paragraph.size())
		{
			std::wstring remaining = paragraph.substr(position);
			std::vector<int> extents;
			int width = 0;
			MeasureString(remaining, *entry, extents, width);

			if (width <= maxWidth)
			{
				if (ellipsis)
					addEllipsisLine(remaining);
				else
					addMeasuredLine(remaining);
				position = paragraph.size();
				break;
			}

			int fit = 0;
			while (fit < static_cast<int>(extents.size()) && extents[fit] <= maxWidth)
				++fit;
			if (fit <= 0)
				fit = 1;

			int breakAt = fit;
			for (int i = fit; i > 0; --i)
			{
				if (IsLineBreakOpportunity(remaining[static_cast<size_t>(i - 1)]))
				{
					breakAt = i;
					break;
				}
			}

			if (breakAt <= 0)
				breakAt = 1;
			AvoidSurrogateSplit(remaining, breakAt);
			if (breakAt > static_cast<int>(remaining.size()))
				breakAt = static_cast<int>(remaining.size());

			std::wstring line = remaining.substr(0, static_cast<size_t>(breakAt));
			while (!line.empty() && (line.back() == L' ' || line.back() == L'\t'))
				line.pop_back();

			if (!line.empty())
			{
				if (ellipsis)
					addEllipsisLine(line);
				else
					addMeasuredLine(line);
			}

			position += static_cast<size_t>(breakAt);
			while (position < paragraph.size() && paragraph[position] == L' ')
				++position;
		}
	}

	layout.height = layout.lines.size() * layout.lineHeight;
	(void)lineLimit;
	return true;
}

bool D3D11TextEngine::EnsureCaptureSurface(int width, int height)
{
	if (width <= 0 || height <= 0)
		return false;

	if (captureBitmap_ && captureWidth_ == width && captureHeight_ == height)
		return captureBits_ != nullptr;

	if (captureOldBitmap_)
	{
		::SelectObject(captureDc_, captureOldBitmap_);
		captureOldBitmap_ = NULL;
	}
	if (captureBitmap_)
	{
		::DeleteObject(captureBitmap_);
		captureBitmap_ = NULL;
	}

	LPVOID bits = nullptr;
	captureBitmap_ = GdiBitmap::CreateDIBBitmap(captureDc_, width, height, true, &bits);
	if (!captureBitmap_)
		return false;

	captureOldBitmap_ = ::SelectObject(captureDc_, captureBitmap_);
	captureBits_ = static_cast<BYTE*>(bits);
	captureWidth_ = width;
	captureHeight_ = height;
	return captureBits_ != nullptr;
}

bool D3D11TextEngine::RasterizeGlyph(FontEntry& font, wchar_t ch, wchar_t low, D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();

	if (ch == L'\0' || ch == L' ' || ch == L'\t')
		return true;

	wchar_t cluster[2] = { ch, low };
	int clusterLength = low != 0 ? 2 : 1;

	// tmHeight comes from the font and can be absurd (a damaged font, an em size
	// of millions); clamp it before the cell size math so the allocation and the
	// memset below cannot overflow or explode.
	int fontHeight = static_cast<int>(font.metrics.tmHeight);
	if (fontHeight < 1)
		fontHeight = 1;
	if (fontHeight > 1024)
		fontHeight = 1024;
	int padX = (std::max)(4, fontHeight);
	int padY = (std::max)(4, fontHeight);
	int cellWidth = (std::max)(48, fontHeight * 3);
	int cellHeight = (std::max)(48, fontHeight * 2 + static_cast<int>(font.metrics.tmExternalLeading));
	if (cellWidth > 4096)
		cellWidth = 4096;
	if (cellHeight > 4096)
		cellHeight = 4096;

	if (!EnsureCaptureSurface(cellWidth, cellHeight))
		return false;

	if (captureBits_ == nullptr)
		return false;
	std::memset(captureBits_, 0, static_cast<size_t>(cellWidth) * cellHeight * 4);

	HGDIOBJ oldFont = ::SelectObject(captureDc_, font.raster);
	if (!oldFont)
		return false;

	::SetBkMode(captureDc_, TRANSPARENT);
	::SetTextColor(captureDc_, RGB(255, 255, 255));
	::ExtTextOutW(captureDc_, padX, padY, 0, nullptr, cluster, clusterLength, nullptr);
	::GdiFlush();
	::SelectObject(captureDc_, oldFont);

	int minX = cellWidth, minY = cellHeight, maxX = -1, maxY = -1;
	for (int y = 0; y < cellHeight; ++y)
	{
		const BYTE* row = captureBits_ + static_cast<size_t>(y) * cellWidth * 4;
		for (int x = 0; x < cellWidth; ++x)
		{
			const BYTE* pixel = row + x * 4;
			BYTE coverage = std::max(pixel[0], std::max(pixel[1], pixel[2]));
			if (coverage == 0)
				continue;
			minX = std::min(minX, x);
			maxX = std::max(maxX, x);
			minY = std::min(minY, y);
			maxY = std::max(maxY, y);
		}
	}

	if (maxX < minX || maxY < minY)
		return true;

	int width = maxX - minX + 1;
	int height = maxY - minY + 1;

	std::vector<BYTE> coverage(static_cast<size_t>(width) * height, 0);
	for (int y = 0; y < height; ++y)
	{
		const BYTE* sourceRow = captureBits_ + static_cast<size_t>(minY + y) * cellWidth * 4;
		BYTE* destRow = coverage.data() + static_cast<size_t>(y) * width;
		for (int x = 0; x < width; ++x)
		{
			const BYTE* pixel = sourceRow + (minX + x) * 4;
			destRow[x] = std::max(pixel[0], std::max(pixel[1], pixel[2]));
		}
	}

	return AddGlyphCoverage(coverage.data(), width, height, minX - padX, minY - padY, glyph);
}

bool D3D11TextEngine::RasterizeGlyphDWrite(FontEntry& font, wchar_t ch, wchar_t low,
	D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();

	if (ch == L'\0' || ch == L' ' || ch == L'\t')
		return true;

	if (!dwriteFactory_ || !font.dwriteFace || font.dwriteEmSize <= 0.0f)
		return false;

	UINT32 codePoint = static_cast<UINT32>(ch);
	if (low != 0)
	{
		UINT32 highValue = static_cast<UINT32>(ch) - 0xD800u;
		UINT32 lowValue = static_cast<UINT32>(low) - 0xDC00u;
		codePoint = 0x10000u + (highValue << 10) + lowValue;
	}

	UINT16 glyphIndex = 0;
	if (FAILED(font.dwriteFace->GetGlyphIndices(&codePoint, 1, &glyphIndex)) || glyphIndex == 0)
		return false;

	float advance = 0.0f;
	DWRITE_GLYPH_RUN run{};
	run.fontFace = font.dwriteFace;
	run.fontEmSize = font.dwriteEmSize;
	run.glyphCount = 1;
	run.glyphIndices = &glyphIndex;
	run.glyphAdvances = &advance;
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
		// Not necessarily whitespace (that is handled above); let the GDI path
		// decide so a visible glyph is never silently dropped.
		return false;
	}

	const int width = bounds.right - bounds.left;
	const int height = bounds.bottom - bounds.top;
	// DirectWrite returns whatever the font face describes; reject absurd bounds
	// before turning them into an allocation size (a negative or overflowing
	// width*height would otherwise wrap into a tiny buffer and then be written
	// past). Nothing legitimate is larger than the atlas itself.
	if (width <= 0 || height <= 0 || width > 4096 || height > 4096)
	{
		analysis->Release();
		return false;
	}
	// Over-allocate by one byte per pixel: some DirectWrite versions align the
	// ClearType rows internally, and this keeps the buffer safe either way.
	std::vector<BYTE> texture(static_cast<size_t>(width) * height * 4, 0);
	hr = analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds,
		texture.data(), static_cast<UINT32>(texture.size()));
	analysis->Release();
	if (FAILED(hr))
		return false;

	std::vector<BYTE> coverage(static_cast<size_t>(width) * height, 0);
	for (int i = 0; i < width * height; ++i)
	{
		const BYTE* pixel = texture.data() + i * 3;
		// ClearType stores per-subpixel coverage; average to grayscale so text
		// remains crisp on transparent surfaces without color fringes.
		coverage[i] = static_cast<BYTE>((pixel[0] + pixel[1] + pixel[2] + 1) / 3);
	}

	const int offsetX = bounds.left;
	const int offsetY = static_cast<int>(font.metrics.tmAscent) + bounds.top;
	if (!AddGlyphCoverage(coverage.data(), width, height, offsetX, offsetY, glyph))
		return false;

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

	// A glyph can never fit when it alone is wider/taller than the usable atlas
	// area; reject it before the wrap math below would place it outside the
	// texture and the UpdateSubresource box would exceed the atlas.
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
		page = CreateAtlasPage();
		if (!page)
			return false;
	}

	// The box must stay inside the atlas even if a page cursor was left near the
	// edge; clamp instead of trusting the caller.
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
	context->UpdateSubresource(page->texture, 0, &box, coverage,
		static_cast<UINT>(width), 0);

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
	page->rowHeight = std::max(page->rowHeight, height);
	return true;
}

bool D3D11TextEngine::GetGlyph(HFONT font, wchar_t ch, wchar_t low, D3D11Glyph& glyph)
{
	glyph = D3D11Glyph();

	CheckResourceGeneration();

	FontEntry* entry = GetFontEntry(font);
	if (!entry)
		return false;

	uint64_t key = MakeGlyphKey(ch, low);
	auto found = entry->glyphs.find(key);
	if (found != entry->glyphs.end())
	{
		glyph = found->second;
		return true;
	}

	if (entry->dwriteFace && RasterizeGlyphDWrite(*entry, ch, low, glyph))
	{
		entry->glyphs[key] = glyph;
		return true;
	}

	if (!RasterizeGlyph(*entry, ch, low, glyph))
		return false;

	entry->glyphs[key] = glyph;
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
