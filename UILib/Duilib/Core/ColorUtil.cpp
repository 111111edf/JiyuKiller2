#include "StdAfx.h"

namespace ui
{

namespace
{

bool IsSpaceChar(wchar_t ch)
{
	return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n';
}

int HexDigitValue(wchar_t ch)
{
	if (ch >= L'0' && ch <= L'9') return ch - L'0';
	if (ch >= L'a' && ch <= L'f') return ch - L'a' + 10;
	if (ch >= L'A' && ch <= L'F') return ch - L'A' + 10;
	return -1;
}

}

bool ColorUtil::ParseColor(const std::wstring& strValue, DWORD& dwArgb)
{
	dwArgb = 0;

	size_t nBegin = 0;
	size_t nEnd = strValue.size();
	while (nBegin < nEnd && IsSpaceChar(strValue[nBegin])) {
		++nBegin;
	}
	while (nEnd > nBegin && IsSpaceChar(strValue[nEnd - 1])) {
		--nEnd;
	}

	if (nEnd <= nBegin || strValue[nBegin] != L'#') {
		return false;
	}

	const size_t nDigits = nEnd - nBegin - 1;
	if (nDigits != 6 && nDigits != 8) {
		return false;
	}

	DWORD dwColor = 0;
	for (size_t i = nBegin + 1; i < nEnd; ++i) {
		int nValue = HexDigitValue(strValue[i]);
		if (nValue < 0) {
			return false;
		}
		dwColor = (dwColor << 4) | static_cast<DWORD>(nValue);
	}

	// #RRGGBB 不带 alpha，按不透明处理，避免用户传入 6 位颜色时得到全透明色。
	if (nDigits == 6) {
		dwColor |= 0xFF000000;
	}

	dwArgb = dwColor;
	return true;
}

std::wstring ColorUtil::ToColorString(DWORD dwArgb)
{
	return StringHelper::Printf(L"#%08X", static_cast<unsigned int>(dwArgb));
}

} // namespace ui
