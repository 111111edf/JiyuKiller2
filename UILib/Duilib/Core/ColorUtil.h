#ifndef UI_CORE_COLORUTIL_H_
#define UI_CORE_COLORUTIL_H_

#pragma once

namespace ui
{

/**
 * @brief 颜色值工具类
 *
 * 负责颜色字面量与 DWORD ARGB 颜色值之间的转换：
 *  - `#AARRGGBB`：8 位十六进制，按 ARGB 解析；
 *  - `#RRGGBB`：6 位十六进制，alpha 固定为 0xFF（不透明）。
 *
 * 颜色名称到颜色值的查表由 Window（窗口内颜色）和 GlobalManager（全局颜色）负责，
 * 本类不访问任何颜色表。十六进制字符大小写不敏感，颜色值首尾允许空白字符，
 * `#` 前缀是必需的。
 */
class UILIB_API ColorUtil
{
public:
	/**
	 * @brief 解析颜色字面量
	 * @param[in] strValue 颜色字面量，如 `#FFFF0000`（ARGB）或 `#FF0000`（不透明 RGB）
	 * @param[out] dwArgb 解析成功时写入 32 位 ARGB 颜色值；解析失败时写入 0
	 * @return 解析成功返回 true，格式非法返回 false
	 * @note `#00000000` 是合法的全透明黑色，此时返回 true 且 dwArgb 为 0，
	 *       因此不能仅凭 dwArgb 为 0 判断解析失败
	 */
	static bool ParseColor(const std::wstring& strValue, DWORD& dwArgb);

	/**
	 * @brief 把 ARGB 颜色值格式化为颜色字面量
	 * @param[in] dwArgb 32 位 ARGB 颜色值（0xAARRGGBB）
	 * @return 形如 `#AARRGGBB` 的颜色字面量
	 */
	static std::wstring ToColorString(DWORD dwArgb);
};

} // namespace ui

#endif // UI_CORE_COLORUTIL_H_
