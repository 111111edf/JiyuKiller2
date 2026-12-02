#include "Core/utils/Tool.h"
#include <stringapiset.h>
#include <chrono>
#include <cstdint>
#include <vector>
#include <random>

// 键代码取键名
std::wstring GetKeyNameByCode(uint32_t vkCode) {
	UINT scanCode = MapVirtualKeyA(vkCode, MAPVK_VK_TO_VSC);

	LONG lParam = (scanCode << 16);
	if (scanCode > 0xFF) lParam |= 0x01000000;

	wchar_t keyName[256] = { 0 };
	GetKeyNameTextW(lParam, keyName, 256);
	return std::wstring(keyName);
}
void CalcRect(const RECT& srcSize, const RECT& dstSize, int mode, RECT& outResult) {
	int srcW = srcSize.right;
	int srcH = srcSize.bottom;
	int dstW = dstSize.right;
	int dstH = dstSize.bottom;
	int dstLeft = dstSize.left;
	int dstTop = dstSize.top;

	if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
		outResult.left = outResult.top = outResult.right = outResult.bottom = 0;
		return;
	}

	switch (mode) {
		case 1: { // 拉伸缩放（完全填充目标区域）
			outResult.left = dstLeft;
			outResult.top = dstTop;
			outResult.right = dstLeft + dstW;
			outResult.bottom = dstTop + dstH;
			break;
		}
		case 2: { // 等比例缩放（保持宽高比，完全显示在目标内，居中）
			int resW, resH;
			// 通过交叉乘法比较宽高比，避免浮点
			if (srcW * dstH < dstW * srcH) { // 目标相对更宽 → 以高度为基准
				resH = dstH;
				resW = srcW * dstH / srcH;   // 按比例计算宽度
			}
			else {                         // 目标相对更高或相等 → 以宽度为基准
				resW = dstW;
				resH = srcH * dstW / srcW;
			}
			// 居中定位
			outResult.left = dstLeft + (dstW - resW) / 2;
			outResult.top = dstTop + (dstH - resH) / 2;
			outResult.right = outResult.left + resW;
			outResult.bottom = outResult.top + resH;
			break;
		}
		case 3: { // 不缩放，居中放置（原大小）
			outResult.left = dstLeft + (dstW - srcW) / 2;
			outResult.top = dstTop + (dstH - srcH) / 2;
			outResult.right = outResult.left + srcW;
			outResult.bottom = outResult.top + srcH;
			break;
		}
		default: { // 未知模式，置空
			outResult.left = outResult.top = outResult.right = outResult.bottom = 0;
			break;
		}
	}
}
std::wstring MakeHash(const std::wstring& Src, const std::wstring& Format) {
	std::size_t h = std::hash<std::wstring>{}(Src);
	wchar_t buf[64] = {};
	swprintf_s(buf, Format.c_str(), h);
	return buf;
}
namespace ____CmdLinedetail {
	template <class CharType>
	inline bool IsSpaceCh(CharType c) {
		return c == static_cast<CharType>(' ') || c == static_cast<CharType>('\t');
	}
	template <class CharType>
	inline bool IsQuoteCh(CharType c) {
		return c == static_cast<CharType>('"');
	}
	template <class CharType>
	void FindProgramEnd(const std::basic_string<CharType>& cmdline,
						size_t& programEnd, size_t& argsBegin) {
		const size_t n = cmdline.size();
		size_t i = 0;
		// 跳过前导空白（一般没有，但稳妥起见）
		while (i < n && IsSpaceCh(cmdline[i])) ++i;
		bool inQuotes = false;
		size_t lastNonQuoteEnd = i;  // 记录"最后一个非引号字符"之后的位置
		while (i < n) {
			CharType c = cmdline[i];
			if (IsQuoteCh(c)) {
				if (!inQuotes) inQuotes = true;
				else {
					if (i + 1 < n && IsQuoteCh(cmdline[i + 1])) {
						i += 2;
						continue;
					}
					inQuotes = false;
				}
				++i;
				continue;
			}
			if (!inQuotes && IsSpaceCh(c)) break; // 找到第一个参数结束
			lastNonQuoteEnd = i + 1;
			++i;
		}
		if (inQuotes) {
			programEnd = n;
			argsBegin = n;
			return;
		}
		programEnd = i;
		argsBegin = i;
		while (argsBegin < n && IsSpaceCh(cmdline[argsBegin])) ++argsBegin;
	}

} // namespace detail
template <class CharType>
void SplitCmdLineImpl(std::basic_string<CharType> cmdline,
					  std::basic_string<CharType>* program,
					  std::basic_string<CharType>* args) {
	if (program) program->clear();
	if (args)    args->clear();
	size_t programEnd = 0, argsBegin = 0;
	____CmdLinedetail::FindProgramEnd(cmdline, programEnd, argsBegin);
	if (program)
		program->assign(cmdline, 0, programEnd);
	if (args)
		args->assign(cmdline, argsBegin, std::basic_string<CharType>::npos);
}
void SplitCmdLine(std::wstring cmdline, std::wstring* program, std::wstring* args) {
	SplitCmdLineImpl<wchar_t>(cmdline, program, args);
}
void SplitCmdLine(std::string cmdline, std::string* program, std::string* args) {
	SplitCmdLineImpl<char>(cmdline, program, args);
}