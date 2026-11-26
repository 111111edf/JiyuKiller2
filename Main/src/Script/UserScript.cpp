#include "UserScript.h"
UserScriptManager::UserScriptManager() {
	State = luaL_newstate();
	if (!State) return;
	bool IsOfficial = false;
	if (IsOfficial) return;
    lua_getglobal(State, "_G");

    lua_pushnil(State);
    lua_setfield(State, -2, "os");
    lua_pushnil(State);
    lua_setfield(State, -2, "io");
    lua_pushnil(State);
    lua_setfield(State, -2, "debug");

    lua_pushnil(State);
    lua_setfield(State, -2, "loadstring");
    lua_pushnil(State);
    lua_setfield(State, -2, "dofile");
    lua_pushnil(State);
    lua_setfield(State, -2, "loadfile");

    lua_getfield(State, -1, "package");
    if (lua_istable(State, -1)) {
        lua_pushnil(State);
        lua_setfield(State, -2, "loadlib");
    }
    lua_pop(State, 2);


    //luabridge::getGlobalNamespace(State)
    //    .beginClass<Calculator>("Calculator")     // 开始注册类
    //        .addConstructor<void(*)()>()          // 注册默认构造函数
    //        .addFunction("add", &Calculator::add) // 注册成员函数
    //        .addFunction("getResult", &Calculator::getResult)
    //        .addStaticFunction("printVersion", &Calculator::printVersion) // 注册静态函数[reference:7]
    //    .endClass();
}

bool UserScriptManager::LoadScript(const std::string name, const std::string Filepath) {
    auto it = ScriptRefs.find(name);
    if (Filepath.empty()) {
        if (it != ScriptRefs.end()) {
            luaL_unref(State, LUA_REGISTRYINDEX, it->second);
            ScriptRefs.erase(it);
        }
        Lasterr.clear();
        return true;
    }
    if (luaL_loadfilex(State, Filepath.c_str(), "t") != LUA_OK) {
        Lasterr = lua_tostring(State, -1);
        lua_pop(State, 1);
        return false;
    }
    int newRef = luaL_ref(State, LUA_REGISTRYINDEX);
    if (it == ScriptRefs.end()) {
        ScriptRefs.emplace(name, newRef);
    }
    else {
        luaL_unref(State, LUA_REGISTRYINDEX, it->second);
        it->second = newRef;
    }
    Lasterr.clear();
    return true;
}

bool UserScriptManager::RunMod() {
    CallFunction("Main", "Start", {});
    return true;
}

int UserScriptManager::GetEnvRefByName(const std::string& scriptName) {
    auto it = ScriptRefs.find(scriptName);
    if (it == ScriptRefs.end()) {
        return 0;
    }
    return it->second;
}

bool UserScriptManager::CallFunction(const std::string& scriptName, const std::string& funcName, const std::vector<LuaArg>& args, int numReturns) {
    return CallFunction(GetEnvRefByName(scriptName), funcName, args, numReturns);
}

bool UserScriptManager::CallFunction(const int EnvRef, const std::string& funcName, const std::vector<LuaArg>& args, int numReturns) {
    lua_rawgeti(State, LUA_REGISTRYINDEX, EnvRef);
    lua_getfield(State, -1, funcName.c_str());
    if (!lua_isfunction(State, -1)) {
        lua_pop(State, 2);
        return false;
    }
    lua_remove(State, -2);
    for (const auto& arg : args) {
        switch (arg.type) {
            case LuaArgType::Nil:
                lua_pushnil(State);
                break;
            case LuaArgType::Boolean:
                lua_pushboolean(State, arg.value.b);
                break;
            case LuaArgType::Number:
                lua_pushnumber(State, arg.value.n);
                break;
            case LuaArgType::String:
                lua_pushstring(State, arg.value.s);
                break;
        }
    }
    int argCount = (int)args.size();
    if (lua_pcall(State, argCount, numReturns, 0) != LUA_OK) {
        Lasterr = lua_tostring(State, -1);
        lua_pop(State, 1);
        return false;
    }
    Lasterr.clear();
    return true;
}

