#include "base/util/json_util.h"

#include <cmath>
#include <cstddef>
#include <exception>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../third_party/json/nlohmann/json.hpp"
#include "base/file/file_util.h"
#include "base/util/string_util.h"

namespace nbase {
namespace {

using Json = nlohmann::ordered_json;

const Json& NullJson() {
	static const Json kNull;
	return kNull;
}

bool Fail(std::string* error, const std::string& message) {
	if (error != nullptr) {
		*error = message;
	}
	return false;
}

void ClearError(std::string* error) {
	if (error != nullptr) {
		error->clear();
	}
}

std::string PathForError(const PathString& path) {
	std::string utf8 = PathToUtf8(path);
	return utf8.empty() ? std::string("<path>") : utf8;
}

// JSON 不能表示 NaN / Infinity；nlohmann/json 默认会把它们输出成 null，
// 这里提前拒绝，避免静默丢数据。
bool ContainsNonFinite(const Json& value) {
	if (value.is_number_float()) {
		return !std::isfinite(value.get<double>());
	}
	if (value.is_array()) {
		for (const Json& item : value) {
			if (ContainsNonFinite(item)) {
				return true;
			}
		}
	}
	if (value.is_object()) {
		for (auto it = value.begin(); it != value.end(); ++it) {
			if (ContainsNonFinite(it.value())) {
				return true;
			}
		}
	}
	return false;
}

// JSON 对象语义上无序；ordered_json 的 operator== 按插入顺序比较，
// 这里对对象按键查找后递归比较，数组仍按下标顺序比较。
bool JsonEquals(const Json& left, const Json& right) {
	if (left.is_object() && right.is_object()) {
		if (left.size() != right.size()) {
			return false;
		}
		for (auto it = left.begin(); it != left.end(); ++it) {
			const auto right_it = right.find(it.key());
			if (right_it == right.end() ||
			    !JsonEquals(it.value(), right_it.value())) {
				return false;
			}
		}
		return true;
	}
	if (left.is_array() && right.is_array()) {
		if (left.size() != right.size()) {
			return false;
		}
		for (size_t index = 0; index < left.size(); ++index) {
			if (!JsonEquals(left.at(index), right.at(index))) {
				return false;
			}
		}
		return true;
	}
	return left == right;
}

}  // namespace

struct JsonValue::Impl {
	Json value;
};

JsonValue::JsonValue() : impl_(std::make_unique<Impl>()) {}

JsonValue::JsonValue(std::nullptr_t) : impl_(std::make_unique<Impl>()) {}

JsonValue::JsonValue(bool value) : impl_(std::make_unique<Impl>()) {
	impl_->value = value;
}

JsonValue::JsonValue(const char* value) : impl_(std::make_unique<Impl>()) {
	if (value != nullptr) {
		impl_->value = std::string(value);
	}
}

JsonValue::JsonValue(const std::string& value)
    : impl_(std::make_unique<Impl>()) {
	impl_->value = value;
}

JsonValue::JsonValue(std::string&& value)
    : impl_(std::make_unique<Impl>()) {
	impl_->value = std::move(value);
}

JsonValue::JsonValue(std::string_view value)
    : impl_(std::make_unique<Impl>()) {
	impl_->value = std::string(value);
}

JsonValue::JsonValue(float value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<double>(value);
}

JsonValue::JsonValue(double value) : impl_(std::make_unique<Impl>()) {
	impl_->value = value;
}

JsonValue::JsonValue(long double value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<double>(value);
}

JsonValue::JsonValue(int value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<int64_t>(value);
}

JsonValue::JsonValue(unsigned int value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<uint64_t>(value);
}

JsonValue::JsonValue(long value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<int64_t>(value);
}

JsonValue::JsonValue(unsigned long value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<uint64_t>(value);
}

JsonValue::JsonValue(long long value) : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<int64_t>(value);
}

JsonValue::JsonValue(unsigned long long value)
    : impl_(std::make_unique<Impl>()) {
	impl_->value = static_cast<uint64_t>(value);
}

JsonValue::~JsonValue() = default;

JsonValue::JsonValue(const JsonValue& other)
    : impl_(other.impl_ ? std::make_unique<Impl>(*other.impl_)
                        : std::make_unique<Impl>()) {}

JsonValue::JsonValue(JsonValue&& other) noexcept = default;

JsonValue& JsonValue::operator=(const JsonValue& other) {
	if (this != &other) {
		if (other.impl_) {
			impl_ = std::make_unique<Impl>(*other.impl_);
		} else {
			impl_ = std::make_unique<Impl>();
		}
	}
	return *this;
}

JsonValue& JsonValue::operator=(JsonValue&& other) noexcept = default;

JsonValue JsonValue::Array() {
	JsonValue result;
	result.impl_->value = Json::array();
	return result;
}

JsonValue JsonValue::Object() {
	JsonValue result;
	result.impl_->value = Json::object();
	return result;
}

JsonType JsonValue::Type() const {
	if (!impl_) {
		return JsonType::kNull;
	}
	switch (impl_->value.type()) {
		case Json::value_t::null:
			return JsonType::kNull;
		case Json::value_t::boolean:
			return JsonType::kBoolean;
		case Json::value_t::number_integer:
			return JsonType::kInteger;
		case Json::value_t::number_unsigned:
			return JsonType::kUnsigned;
		case Json::value_t::number_float:
			return JsonType::kFloat;
		case Json::value_t::string:
			return JsonType::kString;
		case Json::value_t::array:
			return JsonType::kArray;
		case Json::value_t::object:
			return JsonType::kObject;
		default:
			return JsonType::kNull;
	}
}

bool JsonValue::IsNull() const {
	return Type() == JsonType::kNull;
}

bool JsonValue::IsBoolean() const {
	return Type() == JsonType::kBoolean;
}

bool JsonValue::IsInteger() const {
	const JsonType type = Type();
	return type == JsonType::kInteger || type == JsonType::kUnsigned;
}

bool JsonValue::IsUnsigned() const {
	return Type() == JsonType::kUnsigned;
}

bool JsonValue::IsFloat() const {
	return Type() == JsonType::kFloat;
}

bool JsonValue::IsNumber() const {
	const JsonType type = Type();
	return type == JsonType::kInteger || type == JsonType::kUnsigned ||
	       type == JsonType::kFloat;
}

bool JsonValue::IsString() const {
	return Type() == JsonType::kString;
}

bool JsonValue::IsArray() const {
	return Type() == JsonType::kArray;
}

bool JsonValue::IsObject() const {
	return Type() == JsonType::kObject;
}

bool JsonValue::GetBool(bool* value) const {
	if (value == nullptr || !impl_ || !impl_->value.is_boolean()) {
		return false;
	}
	*value = impl_->value.get<bool>();
	return true;
}

bool JsonValue::GetInt64(int64_t* value) const {
	if (value == nullptr || !impl_) {
		return false;
	}
	if (impl_->value.type() == Json::value_t::number_integer) {
		*value = impl_->value.get<int64_t>();
		return true;
	}
	if (impl_->value.type() == Json::value_t::number_unsigned) {
		const uint64_t unsigned_value = impl_->value.get<uint64_t>();
		if (unsigned_value <=
		    static_cast<uint64_t>((std::numeric_limits<int64_t>::max)())) {
			*value = static_cast<int64_t>(unsigned_value);
			return true;
		}
	}
	return false;
}

bool JsonValue::GetUint64(uint64_t* value) const {
	if (value == nullptr || !impl_) {
		return false;
	}
	if (impl_->value.type() == Json::value_t::number_unsigned) {
		*value = impl_->value.get<uint64_t>();
		return true;
	}
	if (impl_->value.type() == Json::value_t::number_integer) {
		const int64_t signed_value = impl_->value.get<int64_t>();
		if (signed_value >= 0) {
			*value = static_cast<uint64_t>(signed_value);
			return true;
		}
	}
	return false;
}

bool JsonValue::GetDouble(double* value) const {
	if (value == nullptr || !impl_ || !impl_->value.is_number()) {
		return false;
	}
	*value = impl_->value.get<double>();
	return true;
}

bool JsonValue::GetString(std::string* value) const {
	if (value == nullptr || !impl_ || !impl_->value.is_string()) {
		return false;
	}
	*value = impl_->value.get<std::string>();
	return true;
}

size_t JsonValue::Size() const {
	if (!impl_) {
		return 0;
	}
	if (impl_->value.is_string()) {
		return impl_->value.get_ref<const std::string&>().size();
	}
	if (impl_->value.is_array() || impl_->value.is_object()) {
		return impl_->value.size();
	}
	return 0;
}

bool JsonValue::Empty() const {
	if (!impl_ || impl_->value.is_null()) {
		return true;
	}
	if (impl_->value.is_string()) {
		return impl_->value.get_ref<const std::string&>().empty();
	}
	if (impl_->value.is_array() || impl_->value.is_object()) {
		return impl_->value.empty();
	}
	return false;
}

bool JsonValue::Get(size_t index, JsonValue* value) const {
	if (value == nullptr || !impl_ || !impl_->value.is_array() ||
	    index >= impl_->value.size()) {
		return false;
	}
	auto result = std::make_unique<Impl>();
	result->value = impl_->value.at(index);
	value->impl_ = std::move(result);
	return true;
}

bool JsonValue::Get(const std::string& key, JsonValue* value) const {
	if (value == nullptr || !impl_ || !impl_->value.is_object()) {
		return false;
	}
	const auto it = impl_->value.find(key);
	if (it == impl_->value.end()) {
		return false;
	}
	auto result = std::make_unique<Impl>();
	result->value = it.value();
	value->impl_ = std::move(result);
	return true;
}

bool JsonValue::Set(size_t index, JsonValue value) {
	if (!impl_ || !impl_->value.is_array() ||
	    index >= impl_->value.size()) {
		return false;
	}
	impl_->value[index] = value.impl_ ? value.impl_->value : NullJson();
	return true;
}

bool JsonValue::Set(const std::string& key, JsonValue value) {
	if (!impl_ || !impl_->value.is_object()) {
		return false;
	}
	impl_->value[key] = value.impl_ ? value.impl_->value : NullJson();
	return true;
}

bool JsonValue::Append(JsonValue value) {
	if (!impl_ || !impl_->value.is_array()) {
		return false;
	}
	impl_->value.push_back(value.impl_ ? value.impl_->value : NullJson());
	return true;
}

bool JsonValue::Insert(size_t index, JsonValue value) {
	if (!impl_ || !impl_->value.is_array() ||
	    index > impl_->value.size()) {
		return false;
	}
	impl_->value.insert(
	    impl_->value.begin() + static_cast<std::ptrdiff_t>(index),
	    value.impl_ ? value.impl_->value : NullJson());
	return true;
}

bool JsonValue::Remove(size_t index) {
	if (!impl_ || !impl_->value.is_array() ||
	    index >= impl_->value.size()) {
		return false;
	}
	impl_->value.erase(impl_->value.begin() +
	                   static_cast<std::ptrdiff_t>(index));
	return true;
}

bool JsonValue::Remove(const std::string& key) {
	if (!impl_ || !impl_->value.is_object()) {
		return false;
	}
	return impl_->value.erase(key) > 0;
}

bool JsonValue::Contains(const std::string& key) const {
	return impl_ && impl_->value.is_object() &&
	       impl_->value.contains(key);
}

std::vector<std::string> JsonValue::Keys() const {
	std::vector<std::string> keys;
	if (!impl_ || !impl_->value.is_object()) {
		return keys;
	}
	keys.reserve(impl_->value.size());
	for (auto it = impl_->value.begin(); it != impl_->value.end(); ++it) {
		keys.push_back(it.key());
	}
	return keys;
}

std::vector<JsonValue> JsonValue::Elements() const {
	std::vector<JsonValue> elements;
	if (!impl_ || !impl_->value.is_array()) {
		return elements;
	}
	elements.reserve(impl_->value.size());
	for (const Json& item : impl_->value) {
		JsonValue value;
		value.impl_->value = item;
		elements.push_back(std::move(value));
	}
	return elements;
}

std::vector<std::pair<std::string, JsonValue>> JsonValue::Entries() const {
	std::vector<std::pair<std::string, JsonValue>> entries;
	if (!impl_ || !impl_->value.is_object()) {
		return entries;
	}
	entries.reserve(impl_->value.size());
	for (auto it = impl_->value.begin(); it != impl_->value.end(); ++it) {
		JsonValue value;
		value.impl_->value = it.value();
		entries.emplace_back(it.key(), std::move(value));
	}
	return entries;
}

bool JsonValue::Clear() {
	if (!impl_) {
		return false;
	}
	if (impl_->value.is_array() || impl_->value.is_object()) {
		impl_->value.clear();
		return true;
	}
	if (impl_->value.is_string()) {
		impl_->value = Json(std::string());
		return true;
	}
	return false;
}

void JsonValue::Reset() {
	if (!impl_) {
		impl_ = std::make_unique<Impl>();
		return;
	}
	impl_->value = Json();
}

bool JsonValue::Dump(std::string* out,
                     bool pretty,
                     int indent,
                     bool ensure_ascii,
                     std::string* error) const {
	ClearError(error);
	if (out == nullptr) {
		return Fail(error, "json output string is null");
	}
	const Json& value = impl_ ? impl_->value : NullJson();
	if (ContainsNonFinite(value)) {
		return Fail(error, "JSON cannot represent NaN or infinity");
	}
	try {
		const int dump_indent = pretty ? (indent < 0 ? 0 : indent) : -1;
		std::string result = value.dump(
		    dump_indent, ' ', ensure_ascii,
		    Json::error_handler_t::strict);
		out->swap(result);
		return true;
	} catch (const std::exception& exception) {
		return Fail(error, std::string("JSON serialization failed: ") +
		                       exception.what());
	}
}

bool JsonValue::operator==(const JsonValue& other) const {
	const Json& left = impl_ ? impl_->value : NullJson();
	const Json& right = other.impl_ ? other.impl_->value : NullJson();
	return JsonEquals(left, right);
}

bool JsonValue::operator!=(const JsonValue& other) const {
	return !(*this == other);
}

bool JsonParse(const std::string& text,
               JsonValue& value,
               std::string* error) {
	return JsonParse(text.data(), text.size(), value, error);
}

bool JsonParse(const void* data,
               size_t size,
               JsonValue& value,
               std::string* error) {
	ClearError(error);
	if (data == nullptr || size == 0) {
		return Fail(error, "JSON input is empty");
	}

	const auto* bytes = static_cast<const unsigned char*>(data);
	size_t offset = 0;
	// 常见文本编辑器会在 UTF-8 文件开头写 BOM；JSON 解析器通常不接受它。
	if (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB &&
	    bytes[2] == 0xBF) {
		offset = 3;
	}
	if (offset == size) {
		return Fail(error, "JSON input is empty");
	}

	const char* first = static_cast<const char*>(data) + offset;
	const char* last = static_cast<const char*>(data) + size;
	const size_t text_size = size - offset;
	if (text_size > (std::numeric_limits<unsigned>::max)() ||
	    !ValidateUTF8Stream(first, static_cast<unsigned>(text_size))) {
		return Fail(error, "JSON input is too large or not valid UTF-8");
	}
	try {
		Json parsed = Json::parse(first, last);
		auto impl = std::make_unique<JsonValue::Impl>();
		impl->value = std::move(parsed);
		value.impl_ = std::move(impl);
		return true;
	} catch (const Json::parse_error& exception) {
		return Fail(error, "JSON parse error at byte " +
		                       std::to_string(exception.byte + offset) +
		                       ": " + exception.what());
	} catch (const std::exception& exception) {
		return Fail(error, std::string("JSON parse error: ") +
		                       exception.what());
	}
}

bool JsonParseFile(const PathString& path,
                   JsonValue& value,
                   std::string* error) {
	ClearError(error);
	std::string text;
	if (!ReadFileToString(path, text)) {
		return Fail(error, "cannot read JSON file: " + PathForError(path));
	}
	return JsonParse(text, value, error);
}

bool JsonSerializeFile(const JsonValue& value,
                       const PathString& path,
                       bool pretty,
                       int indent,
                       bool ensure_ascii,
                       std::string* error) {
	ClearError(error);
	std::string text;
	if (!value.Dump(&text, pretty, indent, ensure_ascii, error)) {
		return false;
	}

	FileHandle file;
	if (!file.Open(path, FileOpenMode::kWrite)) {
		return Fail(error, "cannot open JSON file for writing: " +
		                       PathForError(path) + " (" +
		                       file.LastError() + ")");
	}
	if (!file.WriteAll(text.data(), text.size())) {
		file.Close();
		return Fail(error, "cannot write JSON file: " + PathForError(path) +
		                       " (" + file.LastError() + ")");
	}
	if (!file.Flush()) {
		file.Close();
		return Fail(error, "cannot flush JSON file: " + PathForError(path) +
		                       " (" + file.LastError() + ")");
	}
	if (!file.Close()) {
		return Fail(error, "cannot close JSON file: " + PathForError(path) +
		                       " (" + file.LastError() + ")");
	}
	return true;
}

}  // namespace nbase
