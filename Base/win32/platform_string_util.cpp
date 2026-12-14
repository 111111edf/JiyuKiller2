// Copyright (c) 2013, NetEase Inc. All rights reserved.
//
// wrt(guangguang)
// 2013/8/29
//
// Multi-byte strings and Unicode strings conversion, etc.

#include "base/win32/win_util.h"
#include "platform_string_util.h"

#if defined(OS_WIN)

namespace nbase
{
namespace win32
{

bool MBCSToUnicode(const char* input, std::wstring& output, int code_page)
{
	output.clear();
	if (!input)
		return false;
	const int length = ::MultiByteToWideChar(code_page, 0, input, -1, nullptr, 0);
	if (length <= 0)
		return false;
	output.resize(static_cast<size_t>(length));
	if (::MultiByteToWideChar(code_page, 0, input, -1, &output[0], length) <= 0)
	{
		output.clear();
		return false;
	}
	output.resize(static_cast<size_t>(length - 1));
	return true;
}

bool MBCSToUnicode(const std::string& input, std::wstring& output, int code_page)
{
	output.clear();
	if (input.empty())
		return true;
	const int length = ::MultiByteToWideChar(code_page, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
	if (length <= 0)
		return false;
	output.resize(static_cast<size_t>(length));
	if (::MultiByteToWideChar(code_page, 0, input.data(), static_cast<int>(input.size()), &output[0], length) <= 0)
	{
		output.clear();
		return false;
	}
	return true;
}

bool UnicodeToMBCS(const wchar_t* input, std::string& output, int code_page)
{
	output.clear();
	if (!input)
		return false;
	const int length = ::WideCharToMultiByte(code_page, 0, input, -1, nullptr, 0, nullptr, nullptr);
	if (length <= 0)
		return false;
	output.resize(static_cast<size_t>(length));
	if (::WideCharToMultiByte(code_page, 0, input, -1, &output[0], length, nullptr, nullptr) <= 0)
	{
		output.clear();
		return false;
	}
	output.resize(static_cast<size_t>(length - 1));
	return true;
}

bool UnicodeToMBCS(const std::wstring& input, std::string& output, int code_page)
{
	output.clear();
	if (input.empty())
		return true;
	const int length = ::WideCharToMultiByte(code_page, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
	if (length <= 0)
		return false;
	output.resize(static_cast<size_t>(length));
	if (::WideCharToMultiByte(code_page, 0, input.data(), static_cast<int>(input.size()), &output[0], length, nullptr, nullptr) <= 0)
	{
		output.clear();
		return false;
	}
	return true;
}

std::wstring MBCSToUnicode(const char* input, int code_page)
{
	if (!input)
		return std::wstring();
	const int length = ::MultiByteToWideChar(code_page, 0, input, -1, nullptr, 0);
	if (length <= 1)
		return std::wstring();
	std::wstring result(static_cast<size_t>(length), L'\0');
	if (::MultiByteToWideChar(code_page, 0, input, -1, &result[0], length) <= 0)
		return std::wstring();
	result.resize(static_cast<size_t>(length - 1));
	return result;
}

std::string UnicodeToMBCS(const wchar_t* input, int code_page)
{
	if (!input)
		return std::string();
	const int length = ::WideCharToMultiByte(code_page, 0, input, -1, nullptr, 0, nullptr, nullptr);
	if (length <= 1)
		return std::string();
	std::string result(static_cast<size_t>(length), '\0');
	if (::WideCharToMultiByte(code_page, 0, input, -1, &result[0], length, nullptr, nullptr) <= 0)
		return std::string();
	result.resize(static_cast<size_t>(length - 1));
	return result;
}

std::wstring MBCSToUnicode(const std::string& input, int code_page)
{
	if (input.empty())
		return std::wstring();
	const int length = ::MultiByteToWideChar(code_page, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
	if (length <= 0)
		return std::wstring();
	std::wstring result(static_cast<size_t>(length), L'\0');
	if (::MultiByteToWideChar(code_page, 0, input.data(), static_cast<int>(input.size()), &result[0], length) <= 0)
		return std::wstring();
	return result;
}

std::string UnicodeToMBCS(const std::wstring& input, int code_page)
{
	if (input.empty())
		return std::string();
	const int length = ::WideCharToMultiByte(code_page, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
	if (length <= 0)
		return std::string();
	std::string result(static_cast<size_t>(length), '\0');
	if (::WideCharToMultiByte(code_page, 0, input.data(), static_cast<int>(input.size()), &result[0], length, nullptr, nullptr) <= 0)
		return std::string();
	return result;
}

} // namespace win32
} // namespace nbase

#endif // OS_WIN
