// Base64 encode/decode

#ifndef BASE_UTIL_BASE64_H_
#define BASE_UTIL_BASE64_H_

#include <cstddef>
#include <string>
#include "base/base_export.h"

namespace nbase
{
	/*
	 *	purpose		Encodes the input string in base64.  Returns true if successful and false
	 *              otherwise.  The output string is only modified if successful.
	 */
	BASE_EXPORT bool Base64Encode(const std::string& input, std::string* output);

	/*
	 *	purpose		Decodes the base64 input string.  Returns true if successful and false
	 *              otherwise.  The output string is only modified if successful.
	 */
	BASE_EXPORT bool Base64Decode(const std::string& input, std::string* output);

	// 把 size 字节数据编码成 Base64 后的文本长度（不含结尾 '\0'）。
	// size 超出实现范围（大于 INT_MAX）时返回 0。
	BASE_EXPORT size_t Base64EncodedLength(size_t size);

	// 把 Base64 文本 input 解码后得到的字节数（精确值，已扣除末尾 '=' 填充）。
	// input 为空或长度不是 4 的倍数时返回 0。这里只按长度和填充字符计算，
	// 不校验字符本身是否合法，最终能否解出数据仍以 Base64Decode 的返回值为准。
	BASE_EXPORT size_t Base64DecodedLength(const std::string& input);

	// 把 input 编码成 Base64 并写入 output 指向的字节缓冲区，不额外分配内存。
	// - output：输出缓冲区，末尾会写入一个 '\0'，可直接当 C 字符串使用；
	//   传 nullptr 时不做编码，只返回所需缓冲区大小（即 Base64EncodedLength + 1）。
	// - output_capacity：output 的容量（字节），需不小于 Base64EncodedLength(input.size()) + 1。
	// - 返回：写入 output 的字节数（不含结尾 '\0'）；output 非空但容量不足、
	//   输入过大或编码失败时返回 0。
	BASE_EXPORT size_t Base64Encode(const std::string& input, unsigned char* output, size_t output_capacity);

	// 把 Base64 文本 input 解码成二进制并写入 output 指向的字节缓冲区，
	// 不额外分配内存，也不写结尾 '\0'。
	// - output：输出缓冲区；传 nullptr 时不做解码，只返回所需缓冲区大小。
	// - output_capacity：output 的容量（字节），需不小于 Base64DecodedLength(input)。
	// - 返回：写入 output 的字节数；output 非空但容量不足、input 非法或解码失败时返回 0。
	//   解码失败时 output 可能已被写入部分数据，只有返回值大于 0 时内容才有意义。
	BASE_EXPORT size_t Base64Decode(const std::string& input, unsigned char* output, size_t output_capacity);

}  // namespace nbase

#endif  // BASE_UTIL_BASE64_H_
