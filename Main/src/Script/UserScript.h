#pragma once
#include "Duilib/UIlib.h"
#include "Pages/Pages.h"
#include "lua/lua.hpp"
#include "luabridge/LuaBridge.h"
#include "Core/utils/ThreadTimer.h"
#include "Core/main/main.h"
#include "Controls/CustomVideoPlayer.h"
#define _TT(x) MutiLanSupport::GetInstance()->GetStringViaID(x)
enum class LuaArgType { Nil, Boolean, Number, String };
struct LuaArg {
    LuaArgType type;
    union {
        bool   b;
        double n;
        const char* s;
    } value;
};

class UserScriptManager {
public:
	UserScriptManager();

	bool LoadScript(const std::string name, const std::string Filepath);
	
	bool RunMod();

	int GetEnvRefByName(const std::string& scriptName);

	bool CallFunction(const std::string& scriptName, const std::string& funcName, const std::vector<LuaArg>& args, int numReturns = 0);
	
	bool CallFunction(const int EnvRef, const std::string& funcName, const std::vector<LuaArg>& args, int numReturns = 0);
protected:
	lua_State* State;

	std::map<std::string, int> ScriptRefs;

	std::string Lasterr;

	bool IsOfficial;
};

class UserScriptPage {
	UserScriptPage();
	~UserScriptPage();
};

class UserScriptBridge {
public:
	UserScriptBridge() = default;
	~UserScriptBridge() = default;
	
private:
	friend class MainWindow;
	static bool InitGlobalObjects();
	static void UninitGlobalObjects();
	static bool LoadPlugin();
	static bool OpenVideo(const std::wstring& src);
	static bool AutoLoadControlerProcess();
};