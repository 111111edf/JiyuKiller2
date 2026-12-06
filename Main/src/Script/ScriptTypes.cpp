#include "ScriptTypes.h"

#include "lua/lua.hpp"

#include <cmath>
#include <limits>

namespace script {
namespace {

bool PushValue(lua_State* L, const ScriptValue& value, int depth);

bool PushTable(lua_State* L, const std::shared_ptr<ScriptValue::Table>& table, int depth) {
	if (!table) {
		lua_newtable(L);
		return true;
	}
	if ((int)table->items.size() > ScriptValue::kMaxItems) return false;
	lua_createtable(L, 0, (int)table->items.size());
	for (const auto& item : table->items) {
		if (!PushValue(L, item.first, depth + 1)) return false;
		if (!PushValue(L, item.second, depth + 1)) return false;
		lua_settable(L, -3);
	}
	return true;
}

bool PushValue(lua_State* L, const ScriptValue& value, int depth) {
	if (depth > ScriptValue::kMaxDepth) return false;
	switch (value.GetType()) {
		case ScriptValue::Type::Nil:
			lua_pushnil(L);
			return true;
		case ScriptValue::Type::Boolean: {
			bool b = false;
			if (!value.AsBool(&b)) return false;
			lua_pushboolean(L, b ? 1 : 0);
			return true;
		}
		case ScriptValue::Type::Integer: {
			int64_t i = 0;
			if (!value.AsInteger(&i)) return false;
			lua_pushinteger(L, (lua_Integer)i);
			return true;
		}
		case ScriptValue::Type::Number: {
			double d = 0.0;
			if (!value.AsNumber(&d)) return false;
			lua_pushnumber(L, (lua_Number)d);
			return true;
		}
		case ScriptValue::Type::String: {
			std::string s;
			if (!value.AsString(&s)) return false;
			lua_pushlstring(L, s.data(), s.size());
			return true;
		}
		case ScriptValue::Type::Table:
			return PushTable(L, value.AsTable(), depth);
	}
	return false;
}

/// 把表键转换为 ScriptValue；只接受字符串与整数，其它键跳过
bool ReadTableKey(lua_State* L, int index, ScriptValue* key, bool* skip) {
	*skip = false;
	const int type = lua_type(L, index);
	if (type == LUA_TSTRING) {
		size_t len = 0;
		const char* text = lua_tolstring(L, index, &len);
		if (!text) {
			*skip = true;
			return true;
		}
		*key = ScriptValue(std::string(text, len));
		return true;
	}
	if (type == LUA_TNUMBER && lua_isinteger(L, index)) {
		*key = ScriptValue((int64_t)lua_tointeger(L, index));
		return true;
	}
	*skip = true;
	return true;
}

bool ReadTable(lua_State* L, int index, ScriptValue* out, std::string* error, int depth) {
	if (depth > ScriptValue::kMaxDepth) {
		if (error) *error = "表嵌套层级超过上限";
		return false;
	}
	auto table = std::make_shared<ScriptValue::Table>();
	const int absolute = lua_absindex(L, index);
	lua_pushnil(L);
	while (lua_next(L, absolute) != 0) {
		if ((int)table->items.size() >= ScriptValue::kMaxItems) {
			lua_pop(L, 2);
			if (error) *error = "表项数量超过上限";
			return false;
		}
		ScriptValue key;
		bool skip = false;
		ReadTableKey(L, -2, &key, &skip);
		if (skip) {
			lua_pop(L, 1); // 弹出值，保留键继续遍历
			continue;
		}
		ScriptValue value;
		if (!ScriptValue::FromStack(L, -1, &value, error, depth + 1)) {
			lua_pop(L, 2);
			return false;
		}
		table->items.emplace_back(std::move(key), std::move(value));
		lua_pop(L, 1); // 弹出值，保留键继续遍历
	}
	*out = ScriptValue::MakeTable(std::move(table));
	return true;
}

} // namespace

ScriptValue::ScriptValue() = default;
ScriptValue::ScriptValue(std::nullptr_t) {}
ScriptValue::ScriptValue(bool value) : type_(Type::Boolean), bool_(value) {}
ScriptValue::ScriptValue(int value) : type_(Type::Integer), integer_(value) {}
ScriptValue::ScriptValue(int64_t value) : type_(Type::Integer), integer_(value) {}
ScriptValue::ScriptValue(double value) : type_(Type::Number), number_(value) {}
ScriptValue::ScriptValue(const char* value) {
	if (!value) return;
	type_ = Type::String;
	string_ = value;
}
ScriptValue::ScriptValue(std::string value) : type_(Type::String), string_(std::move(value)) {}
ScriptValue::~ScriptValue() = default;

ScriptValue::ScriptValue(const ScriptValue& other) = default;
ScriptValue::ScriptValue(ScriptValue&& other) noexcept = default;
ScriptValue& ScriptValue::operator=(const ScriptValue& other) = default;
ScriptValue& ScriptValue::operator=(ScriptValue&& other) noexcept = default;

ScriptValue ScriptValue::MakeTable(std::shared_ptr<Table> table) {
	ScriptValue value;
	value.type_ = Type::Table;
	value.table_ = std::move(table);
	return value;
}

void ScriptValue::Reset() {
	type_ = Type::Nil;
	bool_ = false;
	integer_ = 0;
	number_ = 0.0;
	string_.clear();
	table_.reset();
}

bool ScriptValue::AsBool(bool* out) const {
	if (!out || type_ != Type::Boolean) return false;
	*out = bool_;
	return true;
}

bool ScriptValue::AsInteger(int64_t* out) const {
	if (!out || type_ != Type::Integer) return false;
	*out = integer_;
	return true;
}

bool ScriptValue::AsNumber(double* out) const {
	if (!out) return false;
	if (type_ == Type::Number) {
		*out = number_;
		return true;
	}
	if (type_ == Type::Integer) {
		*out = (double)integer_;
		return true;
	}
	return false;
}

bool ScriptValue::AsString(std::string* out) const {
	if (!out || type_ != Type::String) return false;
	*out = string_;
	return true;
}

std::shared_ptr<ScriptValue::Table> ScriptValue::AsTable() const {
	return type_ == Type::Table ? table_ : nullptr;
}

bool ScriptValue::Push(lua_State* L) const {
	if (!L) return false;
	const int top = lua_gettop(L);
	if (!PushValue(L, *this, 0)) {
		lua_settop(L, top);
		return false;
	}
	return true;
}

bool ScriptValue::FromStack(lua_State* L, int index, ScriptValue* out, std::string* error, int depth) {
	if (!L || !out) return false;
	if (depth > kMaxDepth) {
		if (error) *error = "值嵌套层级超过上限";
		return false;
	}
	switch (lua_type(L, index)) {
		case LUA_TNIL:
			*out = ScriptValue();
			return true;
		case LUA_TBOOLEAN:
			*out = ScriptValue(lua_toboolean(L, index) != 0);
			return true;
		case LUA_TNUMBER: {
			if (lua_isinteger(L, index)) {
				*out = ScriptValue((int64_t)lua_tointeger(L, index));
			}
			else {
				*out = ScriptValue((double)lua_tonumber(L, index));
			}
			return true;
		}
		case LUA_TSTRING: {
			size_t len = 0;
			const char* text = lua_tolstring(L, index, &len);
			if (!text) {
				if (error) *error = "无法读取字符串";
				return false;
			}
			*out = ScriptValue(std::string(text, len));
			return true;
		}
		case LUA_TTABLE:
			return ReadTable(L, index, out, error, depth);
		default:
			if (error) *error = "不支持的脚本值类型：" + std::string(lua_typename(L, lua_type(L, index)));
			return false;
	}
}

} // namespace script
