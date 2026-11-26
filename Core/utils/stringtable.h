#pragma once
#include "Core/base_config.h"
#include <string>
#include <map>
#include <vector>
// 字符串表
class StrTable {
    friend class StrTableGroup;
    std::wstring name;
    std::map<std::wstring, std::wstring> val;
public:
    StrTable(const std::wstring& arg_name);
    ~StrTable();
    std::wstring Get(const std::wstring& key);
    std::string Get(const std::string& key);
    void Set(const std::wstring& key, const std::wstring& arg_val);
};
class StrTableGroup {
    std::vector<StrTable> StringTables;
public:
    StrTableGroup() {};
    StrTableGroup(const std::wstring& Table);
    StrTableGroup(const std::string& Table);
    ~StrTableGroup();
    // 载入字符串
    void Load(const std::wstring& Table);
    void Load(const std::string& Table);
    // 读取字符串
    StrTable* Get(const std::wstring& name);
    StrTable* Get(const std::string& name);
    // 通过索引读取字符串
    StrTable* Get(DWORD index);
    // 取所有字符串表数
    int Count();
};