#include "base/network/socket.h"

namespace nbase {

Iocp::~Iocp() {
	Destroy();
}

bool Iocp::Create() {
	if (h_) return true;
	h_ = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 0);
	if (!h_) {
		SetError(ErrorType::Win32, ::GetLastError());
		return false;
	}
	owns_ = true;
	ClearError();
	return true;
}

bool Iocp::Attach(HANDLE hiocp) {
	if (!hiocp) {
		SetError(ErrorType::Win32, ERROR_INVALID_HANDLE);
		return false;
	}
	Destroy();  // 已持有时先释放，避免句柄泄漏
	h_    = hiocp;
	owns_ = false;
	ClearError();
	return true;
}

bool Iocp::Associate(HANDLE s, ULONG_PTR key) {
	if (!h_) {
		SetError(ErrorType::Win32, ERROR_INVALID_HANDLE);
		return false;
	}
	if (reinterpret_cast<SOCKET>(s) == INVALID_SOCKET) {
		SetError(ErrorType::Wsa, WSAENOTSOCK);
		return false;
	}
	if (!CreateIoCompletionPort(s, h_, key, 0)) {
		SetError(ErrorType::Win32, ::GetLastError());
		return false;
	}
	ClearError();
	return true;
}

void Iocp::Destroy() {
	if (h_ && owns_) CloseHandle(h_);
	h_    = nullptr;
	owns_ = false;
	ClearError();
}

}  // namespace nbase
