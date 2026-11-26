// JSON 解析 / 序列化工具（封装 third_party/json，即 nlohmann/json 3.12.0）。
//
// 能力：
//   - 解析任意合法 JSON 文本：null、布尔、整数、无符号整数、浮点数、字符串、
//     数组、对象，以及任意层级的嵌套；
//   - 从 std::string / 内存字节 / 文件读取；写入 std::string / 文件；
//   - 构造、查询、修改任意 JSON 树；
//   - 紧凑或缩进输出，UTF-8 或 ASCII-only 输出；
//   - 保留对象键的插入 / 解析顺序。
//
// 约定：
//   - JSON 文本按 UTF-8 处理；解析时接受 UTF-8 BOM，输出默认 UTF-8；
//   - 数字保留 nlohmann/json 的三种表示：有符号 64 位、无符号 64 位、double；
//     不提供任意精度整数。超出 64 位范围的数字由 nlohmann/json 按 double
//     处理或解析失败，详见 README；
//   - 对象中的重复键按 nlohmann/json 的行为处理（后值覆盖前值）；
//   - JSON 标准不允许 NaN / Infinity；这类值可以构造出来，但 Dump 会失败，
//     不会静默输出成 null；
//   - 所有输出参数仅在函数成功时写入；失败原因通过 error 返回。
//
// 详细设计与限制见 Base/util/README.md。

#ifndef BASE_UTIL_JSON_UTIL_H_
#define BASE_UTIL_JSON_UTIL_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base_export.h"
#include "base/file/file_path.h"

namespace nbase {

/// JSON 值的精确类型。
enum class JsonType {
	kNull,
	kBoolean,
	kInteger,   // 有符号整数
	kUnsigned,  // 无符号整数
	kFloat,     // 浮点数
	kString,
	kArray,
	kObject,
};

/// 一个 JSON 值（值语义，可拷贝、可移动）。
///
/// 内部持有 nlohmann::ordered_json；公开头文件不包含 nlohmann/json，避免把
/// 第三方类型和近 1 MB 的模板头文件暴露给所有调用方。
class BASE_EXPORT JsonValue {
public:
	JsonValue();
	JsonValue(std::nullptr_t);
	JsonValue(bool value);
	JsonValue(const char* value);
	JsonValue(const std::string& value);
	JsonValue(std::string&& value);
	JsonValue(std::string_view value);
	JsonValue(float value);
	JsonValue(double value);
	JsonValue(long double value);
	JsonValue(int value);
	JsonValue(unsigned int value);
	JsonValue(long value);
	JsonValue(unsigned long value);
	JsonValue(long long value);
	JsonValue(unsigned long long value);

	~JsonValue();

	JsonValue(const JsonValue& other);
	JsonValue(JsonValue&& other) noexcept;
	JsonValue& operator=(const JsonValue& other);
	JsonValue& operator=(JsonValue&& other) noexcept;

	/// 创建一个空数组 / 空对象。
	static JsonValue Array();
	static JsonValue Object();

	JsonType Type() const;
	bool IsNull() const;
	bool IsBoolean() const;
	/// 是否为整数（有符号或无符号）；精确类型见 Type()/IsUnsigned()。
	bool IsInteger() const;
	bool IsUnsigned() const;
	bool IsFloat() const;
	/// 是否为任意数字（kInteger / kUnsigned / kFloat）。
	bool IsNumber() const;
	bool IsString() const;
	bool IsArray() const;
	bool IsObject() const;

	// 标量读取：类型不匹配或越界时返回 false，且不修改输出参数。
	bool GetBool(bool* value) const;
	/// 接受有符号整数，或不超过 INT64_MAX 的无符号整数。
	bool GetInt64(int64_t* value) const;
	/// 接受无符号整数，或非负的有符号整数。
	bool GetUint64(uint64_t* value) const;
	/// 接受任意数字；大整数转 double 可能丢失精度。
	bool GetDouble(double* value) const;
	bool GetString(std::string* value) const;

	/// 数组 / 对象的元素数量，字符串的 UTF-8 字节数；其它类型返回 0。
	size_t Size() const;
	/// null、空字符串、空数组、空对象为 true；标量（布尔 / 数字）为 false。
	bool Empty() const;

	/// 数组：读取指定下标。
	bool Get(size_t index, JsonValue* value) const;
	/// 对象：读取指定键；键不存在时返回 false。
	bool Get(const std::string& key, JsonValue* value) const;

	/// 数组：覆盖指定下标（下标必须已存在）。
	bool Set(size_t index, JsonValue value);
	/// 对象：插入或覆盖指定键。
	bool Set(const std::string& key, JsonValue value);
	/// 数组：追加元素。
	bool Append(JsonValue value);
	/// 数组：在指定位置插入（index == Size() 表示追加）。
	bool Insert(size_t index, JsonValue value);
	/// 数组：删除指定下标。
	bool Remove(size_t index);
	/// 对象：删除指定键。
	bool Remove(const std::string& key);

	bool Contains(const std::string& key) const;
	/// 对象的键，保持插入 / 解析顺序；非对象返回空列表。
	std::vector<std::string> Keys() const;
	/// 数组元素的副本；非数组返回空列表。
	std::vector<JsonValue> Elements() const;
	/// 对象的键值对副本；非对象返回空列表。
	std::vector<std::pair<std::string, JsonValue>> Entries() const;

	/// 清空数组 / 对象 / 字符串；其它类型返回 false。
	bool Clear();

	/// 重置为 JSON null。
	void Reset();

	/// 序列化。
	/// @param out 成功时写入 JSON 文本。
	/// @param pretty true 时按 indent 缩进，否则紧凑输出。
	/// @param indent 缩进空格数（pretty 为 true 时生效，负数按 0 处理）。
	/// @param ensure_ascii true 时非 ASCII 字符输出为 \uXXXX。
	bool Dump(std::string* out,
	          bool pretty = false,
	          int indent = 4,
	          bool ensure_ascii = false,
	          std::string* error = nullptr) const;

	/// 结构比较：对象忽略键顺序，数组按下标顺序；数字按数值比较。
	bool operator==(const JsonValue& other) const;
	bool operator!=(const JsonValue& other) const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;

	friend bool JsonParse(const std::string& text,
	                      JsonValue& value,
	                      std::string* error);
	friend bool JsonParse(const void* data,
	                      size_t size,
	                      JsonValue& value,
	                      std::string* error);
};

/// 解析 JSON 文本（UTF-8）。成功时写入 value；失败时 value 不变。
/// 接受一个可选的 UTF-8 BOM；空输入、尾随非空白字符、非法转义等均失败。
BASE_EXPORT bool JsonParse(const std::string& text,
                           JsonValue& value,
                           std::string* error = nullptr);

/// 解析一段带显式长度的 JSON 字节；不依赖 C 字符串终止符。
BASE_EXPORT bool JsonParse(const void* data,
                           size_t size,
                           JsonValue& value,
                           std::string* error = nullptr);

/// 从文件读取并解析 JSON（复用 file_util）。
BASE_EXPORT bool JsonParseFile(const PathString& path,
                               JsonValue& value,
                               std::string* error = nullptr);

/// 将 JSON 序列化并写入文件（复用 file_util 的 FileHandle）。
BASE_EXPORT bool JsonSerializeFile(const JsonValue& value,
                                   const PathString& path,
                                   bool pretty = false,
                                   int indent = 4,
                                   bool ensure_ascii = false,
                                   std::string* error = nullptr);

}  // namespace nbase

#endif  // BASE_UTIL_JSON_UTIL_H_
