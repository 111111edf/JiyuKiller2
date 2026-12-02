// Copyright (c) 2011, NetEase Inc. All rights reserved.
//
// Author: rl
// Date: 2011/6/14
//
// Base64 encode/decode

#include "base64.h"
#include "base/third_party/modp_b64/modp_b64.h"

#include <limits>

namespace nbase
{
namespace
{
// modp_b64 的 C 接口用 int 传递长度，超出范围直接拒绝，避免截断。
bool IsSupportedSize(size_t size)
{
	return size <= static_cast<size_t>((std::numeric_limits<int>::max)());
}
}  // namespace

bool Base64Encode(const std::string& input, std::string* output)
{
	if (output == nullptr)
		return false;

	std::string temp;
	temp.resize(modp_b64_encode_len(input.size()));  // makes room for null byte

	// null terminates result since result is base64 text!
	int input_size = static_cast<int>(input.size());
	int output_size= modp_b64_encode(&(temp[0]), input.data(), input_size);
	if (output_size < 0)
		return false;

	temp.resize(output_size);  // strips off null byte
	output->swap(temp);
	return true;
}

bool Base64Decode(const std::string& input, std::string* output)
{
	if (output == nullptr)
		return false;

	std::string temp;
	temp.resize(modp_b64_decode_len(input.size()));

	// does not null terminate result since result is binary data!
	int input_size = static_cast<int>(input.size());
	int output_size = modp_b64_decode(&(temp[0]), input.data(), input_size);
	if (output_size < 0)
		return false;

	temp.resize(output_size);
	output->swap(temp);
	return true;
}

size_t Base64EncodedLength(size_t size)
{
	if (!IsSupportedSize(size))
		return 0;
	// modp_b64_encode_strlen 只算文本长度，不含结尾 '\0'。
	return static_cast<size_t>(modp_b64_encode_strlen(size));
}

size_t Base64DecodedLength(const std::string& input)
{
	const size_t length = input.size();
	if (length == 0 || !IsSupportedSize(length) || (length % 4) != 0)
		return 0;

	// 每 4 个字符解出 3 字节，末尾最多两个 '=' 填充不产生数据。
	size_t decoded = length / 4 * 3;
	if (input[length - 1] == '=')
	{
		--decoded;
		if (length >= 2 && input[length - 2] == '=')
			--decoded;
	}
	return decoded;
}

size_t Base64Encode(const std::string& input, unsigned char* output, size_t output_capacity)
{
	if (!IsSupportedSize(input.size()))
		return 0;

	const size_t encoded_length = static_cast<size_t>(modp_b64_encode_strlen(input.size()));
	const size_t required       = encoded_length + 1;  // modp_b64_encode 会在末尾写 '\0'
	if (output == nullptr)
		return required;
	if (output_capacity < required)
		return 0;

	const int written = modp_b64_encode(reinterpret_cast<char*>(output), input.data(),
	                                    static_cast<int>(input.size()));
	if (written <= 0)
		return 0;  // 失败，或空输入（此时只写了结尾 '\0'）
	// modp_b64_encode 返回写入的文本长度（不含结尾 '\0'）。
	return static_cast<size_t>(written);
}

size_t Base64Decode(const std::string& input, unsigned char* output, size_t output_capacity)
{
	const size_t decoded_length = Base64DecodedLength(input);
	if (decoded_length == 0)  // 空输入或长度非法
		return 0;

	if (output == nullptr)
		return decoded_length;
	if (output_capacity < decoded_length)
		return 0;

	const int written = modp_b64_decode(reinterpret_cast<char*>(output), input.data(),
	                                    static_cast<int>(input.size()));
	if (written < 0)
		return 0;
	return static_cast<size_t>(written);
}

}  // namespace nbase
