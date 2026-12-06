#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// 前置声明，避免 Script 公共头依赖 Lua 头文件
struct lua_State;

namespace script {

/// <summary>
/// 脚本与 C++ 之间传递的值。
/// 只承载可安全跨边界复制的类型：nil / bool / 整数 / 浮点 / UTF-8 字符串 / 表。
/// 表用键值对序列表示（键允许字符串或整数），用于命令行参数、HTTP 结果等。
/// </summary>
class ScriptValue {
public:
	struct Table;

	enum class Type { Nil, Boolean, Integer, Number, String, Table };

	ScriptValue();
	explicit ScriptValue(std::nullptr_t);
	explicit ScriptValue(bool value);
	explicit ScriptValue(int value);
	explicit ScriptValue(int64_t value);
	explicit ScriptValue(double value);
	explicit ScriptValue(const char* value);
	explicit ScriptValue(std::string value);
	~ScriptValue();

	ScriptValue(const ScriptValue& other);
	ScriptValue(ScriptValue&& other) noexcept;
	ScriptValue& operator=(const ScriptValue& other);
	ScriptValue& operator=(ScriptValue&& other) noexcept;

	static ScriptValue MakeTable(std::shared_ptr<Table> table);

	Type GetType() const { return type_; }
	bool IsNil() const { return type_ == Type::Nil; }
	bool IsBoolean() const { return type_ == Type::Boolean; }
	bool IsInteger() const { return type_ == Type::Integer; }
	bool IsNumber() const { return type_ == Type::Number || type_ == Type::Integer; }
	bool IsString() const { return type_ == Type::String; }
	bool IsTable() const { return type_ == Type::Table; }

	/// 类型不匹配时返回 false 且不修改输出参数
	bool AsBool(bool* out) const;
	bool AsInteger(int64_t* out) const;
	bool AsNumber(double* out) const;
	bool AsString(std::string* out) const;
	std::shared_ptr<Table> AsTable() const;

	/// 压入 Lua 栈；失败时不改变栈
	bool Push(lua_State* L) const;
	/// 读取栈上 index 处的值；表最多展开 kMaxDepth 层、kMaxItems 项
	static bool FromStack(lua_State* L, int index, ScriptValue* out, std::string* error, int depth = 0);

	static constexpr int kMaxDepth = 16;
	static constexpr int kMaxItems = 1024;

private:
	void Reset();

	Type type_ = Type::Nil;
	bool bool_ = false;
	int64_t integer_ = 0;
	double number_ = 0.0;
	std::string string_;
	std::shared_ptr<Table> table_;
};

struct ScriptValue::Table {
	std::vector<std::pair<ScriptValue, ScriptValue>> items;
};

/// <summary>
/// 把后台线程产生的结果投递回脚本所属线程（UI 线程）。
/// 返回 false 表示目标线程已不可用，调用方应放弃这次投递。
/// </summary>
class IScriptDispatcher {
public:
	virtual ~IScriptDispatcher() = default;
	virtual bool PostToMainThread(std::function<void()> task) = 0;
};

} // namespace script
