#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace script {

/// 脚本根目录下的一个顶层 .lua 文件
struct ScriptFileInfo {
	std::wstring fileName;  // 仅文件名（含 .lua）
	std::wstring fullPath;
	uint64_t writeTime = 0; // FILETIME 合并为 64 位，用于检测文件变化
	uint64_t size = 0;
};

/// <summary>
/// 列出脚本根目录下的顶层 *.lua 文件（不递归，模块子目录通过 require("子目录.模块") 使用）。
/// 按文件名排序；目录不存在视为没有脚本（返回 true 且 files 为空）。
/// </summary>
bool ListScriptFiles(const std::wstring& scriptRoot, std::vector<ScriptFileInfo>* files, std::string* error);

} // namespace script
