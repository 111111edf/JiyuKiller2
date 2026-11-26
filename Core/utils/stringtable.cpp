#include "Core/utils/stringtable.h"
#include "Base/win32/platform_string_util.h"
using namespace nbase;
StrTable::StrTable(const std::wstring& arg_name)
    : name(arg_name)
{ }
StrTable::~StrTable() { 
    val.clear(); 
}
std::wstring StrTable::Get(const std::wstring& key) {
    auto it = val.find(key);
    if (it == val.end()) return std::wstring();
    return it->second;
}
std::string StrTable::Get(const std::string& key) {
    std::wstring wkey;
    if (!win32::MBCSToUnicode(key, wkey)) return std::string();
    auto it = val.find(wkey);
    if (it == val.end()) return std::string();
    std::string ret;
    if (!win32::UnicodeToMBCS(it->second, ret)) return std::string();
    return ret;
}
void StrTable::Set(const std::wstring& key, const std::wstring& arg_val) {
    auto it = val.find(key);
    if (it == val.end()) {
        val.emplace(key, arg_val);
        return;
    }
    it->second = arg_val;
}
void StrTableGroup::Load(const std::wstring& Table) {
    size_t pos = 0;
    while (pos < Table.length()) {
        size_t lineend_pos = Table.find(L"\r\n", pos);
        if (lineend_pos == std::wstring::npos) lineend_pos = Table.length();

        size_t name_end = Table.find(L' ', pos);
        if (name_end == std::wstring::npos || name_end >= lineend_pos) name_end = lineend_pos;

        std::wstring name = Table.substr(pos, name_end - pos);
        StringTables.push_back(StrTable(name));

        size_t cur = name_end;
        while (cur < lineend_pos) {
            while (cur < lineend_pos && Table[cur] == L' ') ++cur;
            if (cur >= lineend_pos) break;

            size_t key_start = cur;
            size_t eq_pos = Table.find(L'=', cur);
            if (eq_pos == std::wstring::npos || eq_pos >= lineend_pos) break;
            std::wstring key = Table.substr(key_start, eq_pos - key_start);

            cur = eq_pos + 1;
            while (cur < lineend_pos && Table[cur] == L' ') ++cur;
            if (cur >= lineend_pos || Table[cur] != L'\"') break;

            size_t val_start = cur + 1;
            size_t val_end = Table.find(L'\"', val_start);
            if (val_end == std::wstring::npos || val_end >= lineend_pos) break;

            std::wstring value = Table.substr(val_start, val_end - val_start);
            StringTables.back().Set(key, value);

            cur = val_end + 1;
        }
        pos = lineend_pos + 2;
    }
}
void StrTableGroup::Load(const std::string& Table) {
    std::wstring wTable;
    if (!win32::MBCSToUnicode(Table, wTable)) return;
    return Load(wTable);
}
StrTable* StrTableGroup::Get(const std::wstring& name) {
    if (StringTables.size() <= 0) return nullptr;
    for (auto& str : StringTables) if (name == str.name) return &str;
    return nullptr;
}
StrTable* StrTableGroup::Get(const std::string& name) {
    std::wstring wname;
    if (!win32::MBCSToUnicode(name, wname)) return nullptr;
    return Get(wname);
}
StrTable* StrTableGroup::Get(DWORD index) {
    if (index >= StringTables.size()) return nullptr;
    return &StringTables[index];
}
int StrTableGroup::Count() {
    return StringTables.size();
}
StrTableGroup::StrTableGroup(const std::wstring& Table) {
    Load(Table);
}
StrTableGroup::StrTableGroup(const std::string& Table) {
    Load(Table);
}
StrTableGroup::~StrTableGroup() {
    StringTables.clear();
}
