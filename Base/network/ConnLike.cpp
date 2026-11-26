#include "base/network/socket.h"

#include <algorithm>
#include <limits>

namespace nbase {

bool CustomConnLike::PrepareIo(SocketIoContext* io, PBYTE buffer, size_t size) {
	if (!io || !buffer || size == 0) {
		LastErr = WSAEINVAL;
		return false;
	}
	if (io->sock == INVALID_SOCKET) io->sock = Socketobject;  // 连接类默认使用本对象套接字
	if (io->sock == INVALID_SOCKET || Socketobject == INVALID_SOCKET) {
		LastErr = WSAENOTCONN;
		return false;
	}
	io->SetBuffer(buffer, size);
	io->self = this;
	io->ResetOverlapped();
	return true;
}

bool CustomConnLike::PostRecv(SocketRecvContext* ctx) {
	if (!ctx || !ctx->buffer) {
		LastErr = WSAEINVAL;
		return false;
	}
	++PendingRecv_;
	if (!PrepareIo(ctx, ctx->buffer, std::min(BufSize, ctx->capacity)) || !SubmitRecv(ctx)) {
		--PendingRecv_;
		return false;
	}
	return true;
}

bool CustomConnLike::PostSend(SocketSendContext* ctx) {
	if (!ctx || !ctx->buffer || ctx->size == 0) {
		LastErr = WSAEINVAL;
		return false;
	}
	if (ctx->offset > ctx->size) {
		LastErr = WSAEINVAL;
		return false;
	}
	const size_t remain = ctx->size - ctx->offset;
	if (remain > static_cast<size_t>((std::numeric_limits<ULONG>::max)())) {
		LastErr = WSAEMSGSIZE;
		return false;
	}
	return PrepareIo(ctx, ctx->buffer + ctx->offset, remain) && SubmitSend(ctx);
}

void CustomConnLike::HandleRecv(SocketRecvContext* ctx, DWORD bytes, BOOL ok) {
	if (!ctx) return;
	if (PendingRecv_.load() > 0) --PendingRecv_;  // 即使停止也要记账，供延迟回收判断
	if (!IsRunning) return;

	if (!ok) {
		LastErr = ctx->errCode;
		// 对端异常断开按“关闭”处理，其余错误尝试重新投递。
		if (LastErr == WSAECONNRESET || LastErr == WSAECONNABORTED || LastErr == WSAENETRESET)
			OnZeroBytes(ctx);
		else
			RePostOrReport(ctx);
		return;
	}
	if (bytes == 0) {
		OnZeroBytes(ctx);
		return;
	}

	ctx->bytesTransferred = bytes;
	if (!OnRecvData(ctx, bytes)) {
		IsRunning = false;  // 上层要求停止（共享 IOCP 时由拥有者回收本对象）
		return;
	}
	RePostOrReport(ctx);
}

void CustomConnLike::HandleSend(SocketSendContext* ctx, DWORD bytes, BOOL ok) {
	if (!ctx) return;

	std::unique_ptr<SocketSendContext> owned;
	{
		std::lock_guard<std::mutex> lk(SendMtx);
		auto it = std::find_if(PendingSends.begin(), PendingSends.end(),
			[ctx](const std::unique_ptr<SocketSendContext>& p) { return p.get() == ctx; });
		if (it == PendingSends.end()) return;  // 已停止并清理
		owned = std::move(*it);
		PendingSends.erase(it);
	}
	if (!IsRunning) return;  // 停止后只回收上下文，不再回调/续发

	owned->bytesTransferred = static_cast<DWORD>(owned->offset + bytes);
	const bool stream = (SockType == SocketType::socketServer || SockType == SocketType::socketClient);
	if (ok && stream && bytes == 0 && owned->bytesTransferred < owned->size) {
		// 0 字节完成通常表示连接已断开，避免无限续发。
		owned->errCode = WSAECONNABORTED;
		ok = FALSE;
	}
	if (ok && stream && owned->bytesTransferred < owned->size) {
		// TCP 可能部分发送：调整偏移后续发剩余数据，完成后再上报 SEND_DONE。
		owned->offset = owned->bytesTransferred;
		SocketSendContext* raw = owned.get();
		{
			std::lock_guard<std::mutex> lk(SendMtx);
			PendingSends.push_back(std::move(owned));
		}
		if (PostSend(raw)) return;

		// 续发投递失败：取回上下文并按发送失败上报。
		std::unique_ptr<SocketSendContext> failed;
		{
			std::lock_guard<std::mutex> lk(SendMtx);
			auto it = std::find_if(PendingSends.begin(), PendingSends.end(),
				[raw](const std::unique_ptr<SocketSendContext>& p) { return p.get() == raw; });
			if (it != PendingSends.end()) {
				failed = std::move(*it);
				PendingSends.erase(it);
			}
		}
		if (!failed) return;  // 已被停止路径清理
		failed->errCode = LastErr;
		OnSendCompletion(failed.get(), FALSE);
		if (!Notify(SocketEventType::SEND_ERROR)) IsRunning = false;
		return;
	}

	if (!ok) LastErr = owned->errCode;
	OnSendCompletion(owned.get(), ok);

	if (!Notify(ok ? SocketEventType::SEND_DONE : SocketEventType::SEND_ERROR))
		IsRunning = false;
}

void CustomConnLike::RePostOrReport(SocketRecvContext* ctx) {
	if (!IsRunning) return;
	if (PostRecv(ctx)) return;
	// 重新投递失败：上报一次错误并停止本对象；共享 IOCP 时由端口拥有者回收。
	Notify(SocketEventType::ERROR_OCCUR);
	IsRunning = false;
}

bool CustomConnLike::InvokeRecvCallback(SocketRecvContext* ctx) {
	CurrentRecvCtx = ctx;
	const bool keepRunning = Notify(SocketEventType::RECV_DATA);
	CurrentRecvCtx = nullptr;
	return keepRunning;
}

bool CustomConnLike::SubmitSendContext(std::unique_ptr<SocketSendContext> sc) {
	if (!sc) {
		LastErr = WSAEINVAL;
		return false;
	}
	// 持锁投递：避免 WSASend 返回前完成包已被 HandleSend 取走并释放 ctx。
	std::lock_guard<std::mutex> lk(SendMtx);
	if (PendingSends.size() >= kMaxPendingSends) {
		LastErr = WSAEWOULDBLOCK;
		return false;
	}
	SocketSendContext* raw = sc.get();
	PendingSends.push_back(std::move(sc));
	if (PostSend(raw)) return true;
	PendingSends.pop_back();  // 持锁期间 HandleSend 无法并发修改
	return false;
}

void CustomConnLike::CleanupContexts() {
	{
		std::lock_guard<std::mutex> lk(SendMtx);
		PendingSends.clear();
	}
	RecvCtxs.clear();
	CurrentRecvCtx = nullptr;
	PendingRecv_   = 0;
}

bool CustomConnLike::HasPendingIo() {
	if (PendingRecv_.load() != 0) return true;
	std::lock_guard<std::mutex> lk(SendMtx);
	return !PendingSends.empty();
}

}  // namespace nbase
