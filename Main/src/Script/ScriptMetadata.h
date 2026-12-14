#pragma once

#include <string>

namespace script {

/// 脚本顶部的元数据块：
/// --[[
/// @title 标题
/// @comment 简介
/// --]]
/// 字段值均为 UTF-8；未提供时为空。
struct ScriptMetadata {
	std::string title;
	std::string comment;
};

/// <summary>
/// 解析脚本源码顶部的 --[[ ... --]] 元数据块。
/// 支持 @title；@comment 以及常见拼写错误（@coment/@commet/@comments/@commnet/@commment）。
/// 字段值可写在同一行，也可写到后续行（直到下一个 @ 字段或块结束）。
/// 没有顶部块或块未闭合返回 false，metadata 被清空。
/// </summary>
bool ParseScriptMetadata(const std::string& source, ScriptMetadata* metadata);

/// <summary>
/// 只读取文件开头（最多 16KB）并解析元数据；失败/无块返回 false，metadata 被清空。
/// </summary>
bool ReadScriptMetadata(const std::wstring& filePath, ScriptMetadata* metadata);

} // namespace script
