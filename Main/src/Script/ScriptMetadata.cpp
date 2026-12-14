#include "ScriptMetadata.h"

#include "Base/file/file_util.h"

#include <cctype>
#include <cstddef>
#include <string>

namespace script {
namespace {

constexpr size_t kMaxMetadataBytes = 16 * 1024;

bool IsSpaceChar(char ch) {
	return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v';
}

std::string Trim(const std::string& text) {
	size_t begin = 0;
	size_t end = text.size();
	while (begin < end && IsSpaceChar(text[begin])) ++begin;
	while (end > begin && IsSpaceChar(text[end - 1])) --end;
	return text.substr(begin, end - begin);
}

std::string ToLower(std::string text) {
	for (char& ch : text) {
		ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	}
	return text;
}

bool IsCommentTag(const std::string& tag) {
	// 用户约定字段为 @comment；容忍常见拼写错误（大小写不敏感）
	static const char* const kAliases[] = {
		"comment", "coment", "commet", "comments", "commnet", "commment", "commentt",
	};
	for (const char* alias : kAliases) {
		if (tag == alias) return true;
	}
	return false;
}

void AppendValue(std::string& field, const std::string& value) {
	if (value.empty()) return;
	if (!field.empty()) field += ' ';
	field += value;
}

} // namespace

bool ParseScriptMetadata(const std::string& source, ScriptMetadata* metadata) {
	if (!metadata) return false;
	metadata->title.clear();
	metadata->comment.clear();

	size_t pos = 0;
	// UTF-8 BOM
	if (source.size() >= 3 &&
		static_cast<unsigned char>(source[0]) == 0xEF &&
		static_cast<unsigned char>(source[1]) == 0xBB &&
		static_cast<unsigned char>(source[2]) == 0xBF) {
		pos = 3;
	}
	while (pos < source.size() && IsSpaceChar(source[pos])) ++pos;
	if (source.compare(pos, 4, "--[[") != 0) return false;

	const size_t blockStart = pos + 4;
	const size_t blockEnd = source.find("--]]", blockStart);
	if (blockEnd == std::string::npos) return false;

	enum class Field { None, Title, Comment };
	Field current = Field::None;

	size_t lineStart = blockStart;
	while (lineStart < blockEnd) {
		size_t lineEnd = source.find('\n', lineStart);
		if (lineEnd == std::string::npos || lineEnd > blockEnd) lineEnd = blockEnd;
		const std::string line = Trim(source.substr(lineStart, lineEnd - lineStart));

		if (!line.empty()) {
			if (line[0] == '@') {
				size_t tagEnd = 1;
				while (tagEnd < line.size() && !IsSpaceChar(line[tagEnd]) && line[tagEnd] != ':') ++tagEnd;
				const std::string tag = ToLower(line.substr(1, tagEnd - 1));
				size_t valueStart = tagEnd;
				while (valueStart < line.size() && (IsSpaceChar(line[valueStart]) || line[valueStart] == ':')) {
					++valueStart;
				}
				const std::string value = Trim(line.substr(valueStart));

				if (tag == "title") {
					current = Field::Title;
					AppendValue(metadata->title, value);
				}
				else if (IsCommentTag(tag)) {
					current = Field::Comment;
					AppendValue(metadata->comment, value);
				}
				else {
					current = Field::None;
				}
			}
			else if (current == Field::Title) {
				AppendValue(metadata->title, line);
			}
			else if (current == Field::Comment) {
				AppendValue(metadata->comment, line);
			}
		}

		if (lineEnd >= blockEnd) break;
		lineStart = lineEnd + 1;
	}
	return true;
}

bool ReadScriptMetadata(const std::wstring& filePath, ScriptMetadata* metadata) {
	if (!metadata) return false;
	metadata->title.clear();
	metadata->comment.clear();

	nbase::FileHandle file;
	if (!file.Open(nbase::PathString(filePath), nbase::FileOpenMode::kRead)) return false;

	std::string buffer(kMaxMetadataBytes, '\0');
	size_t bytesRead = 0;
	if (!file.Read(buffer.data(), buffer.size(), &bytesRead)) return false;
	buffer.resize(bytesRead);
	return ParseScriptMetadata(buffer, metadata);
}

} // namespace script
