#pragma once

#include <string>

/// <summary>
/// 宿主能力门面：把 Main::* 的初始化与常用动作收拢在一处。
/// 与脚本无关，UI 与脚本 API 都通过它访问 Core，避免两处各写一份。
/// </summary>
class HostBridge {
public:
	HostBridge() = delete;

	static bool Initialize();
	static void Shutdown();
	static bool AttachControlerProcess();
	static bool OpenVideo(const std::wstring& source);
};
