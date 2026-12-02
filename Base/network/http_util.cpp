#include "base/network/http_util.h"

#include "base/encrypt/encrypt.h"
#include "base/network/network_util.h"
#include "base/network/socket.h"
#include "base/util/string_util.h"
#include "base/util/base64.h"

#include "zlib.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "snmpapi.lib")
#pragma comment(lib, "Netapi32.lib")

namespace nbase {

namespace {

constexpr size_t kMaxHttpHeaderBytes = 64 * 1024;
constexpr size_t kMaxHttpBodyBytes   = 32 * 1024 * 1024;
constexpr int    kDefaultTimeoutMs   = 10000;

bool IsTokenChar(unsigned char c) {
	if (c >= 0x80) return false;
	if (std::isalnum(c)) return true;
	switch (c) {
	case '!': case '#': case '$': case '%': case '&': case '\'': case '*':
	case '+': case '-': case '.': case '^': case '_': case '`': case '|': case '~':
		return true;
	default:
		return false;
	}
}

bool IsValidToken(const std::string& value) {
	if (value.empty()) return false;
	for (unsigned char c : value) {
		if (!IsTokenChar(c)) return false;
	}
	return true;
}

bool IsValidHeaderValue(const std::string& value) {
	for (unsigned char c : value) {
		if (c == '\r' || c == '\n' || c == 0) return false;
	}
	return true;
}

bool IsValidHost(const std::string& host) {
	if (host.empty()) return false;
	for (unsigned char c : host) {
		if (c <= 0x20 || c == 0x7F) return false;
		if (c == '/' || c == '?' || c == '#' || c == '@' || c == '[' || c == ']') return false;
	}
	return true;
}

bool IsValidTarget(const std::string& target) {
	if (target.empty()) return false;
	for (unsigned char c : target) {
		if (c <= 0x20 || c == 0x7F) return false;
	}
	return true;
}

bool ParseHexUInt64(const std::string& text, uint64_t& value) {
	if (text.empty() || text.size() > 16) return false;
	uint64_t v = 0;
	for (char c : text) {
		uint64_t digit = 0;
		if (c >= '0' && c <= '9') digit = static_cast<uint64_t>(c - '0');
		else if (c >= 'a' && c <= 'f') digit = static_cast<uint64_t>(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') digit = static_cast<uint64_t>(c - 'A' + 10);
		else return false;
		v = v * 16 + digit;
	}
	value = v;
	return true;
}

bool ParsePort(const std::string& text, uint16_t& port) {
	uint64_t v = 0;
	if (!StringToUInt64(text, v) || v == 0 || v > 65535) return false;
	port = static_cast<uint16_t>(v);
	return true;
}

int RemainingMs(const std::chrono::steady_clock::time_point& deadline) {
	const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
		deadline - std::chrono::steady_clock::now()).count();
	if (remaining <= 0) return 0;
	if (remaining > INT_MAX) return INT_MAX;
	return static_cast<int>(remaining);
}

bool IsRedirectStatus(int statusCode) {
	return statusCode == 301 || statusCode == 302 || statusCode == 303 ||
		statusCode == 307 || statusCode == 308;
}

// ---------------- HTTP 响应解析 ----------------
class HttpResponseParser {
public:
	explicit HttpResponseParser(bool noBody) : noBody_(noBody) {}

	bool Feed(const char* data, size_t size);
	bool FinishOnClose();

	bool complete() const { return complete_; }
	const std::string& error() const { return error_; }
	const HttpResponse& response() const { return response_; }

private:
	void ParseHeaders();
	void ParseBody();
	void ParseChunked();
	bool Fail(const char* message) { error_ = message; return false; }
	std::string Header(const char* name) const { return response_.headers.Get(name); }

	bool         noBody_        = false;
	std::string  buffer_;
	size_t       bodyStart_     = 0;
	size_t       chunkPos_      = 0;
	bool         headersParsed_ = false;
	bool         chunked_       = false;
	bool         complete_      = false;
	long long    contentLength_ = -1;
	std::string  body_;
	std::string  error_;
	HttpResponse response_;
};

bool HttpResponseParser::Feed(const char* data, size_t size) {
	if (complete_ || !error_.empty() || !data || size == 0) return complete_;

	buffer_.append(data, size);
	if (!headersParsed_) {
		ParseHeaders();
		if (!error_.empty() || !headersParsed_) return complete_;
	}
	if (!complete_) ParseBody();
	return complete_;
}

void HttpResponseParser::ParseHeaders() {
	const size_t headerEnd = buffer_.find("\r\n\r\n");
	if (headerEnd == std::string::npos) {
		if (buffer_.size() > kMaxHttpHeaderBytes) Fail("response header too large");
		return;
	}
	if (headerEnd > kMaxHttpHeaderBytes) {
		Fail("response header too large");
		return;
	}

	const size_t lineEnd = buffer_.find("\r\n");
	const std::string statusLine = buffer_.substr(0, lineEnd == std::string::npos ? headerEnd : lineEnd);
	if (!StringStartsWithNoCase(statusLine, "HTTP/")) {
		Fail("invalid HTTP status line");
		return;
	}

	const size_t firstSpace = statusLine.find(' ');
	if (firstSpace == std::string::npos) {
		Fail("invalid HTTP status line");
		return;
	}
	const size_t secondSpace = statusLine.find(' ', firstSpace + 1);
	const size_t codeBegin   = firstSpace + 1;
	const size_t codeEnd     = (secondSpace == std::string::npos) ? statusLine.size() : secondSpace;
	const std::string codeText = statusLine.substr(codeBegin, codeEnd - codeBegin);
	if (codeText.size() != 3) {
		Fail("invalid HTTP status code");
		return;
	}
	int statusCode = 0;
	for (char c : codeText) {
		if (c < '0' || c > '9') {
			Fail("invalid HTTP status code");
			return;
		}
		statusCode = statusCode * 10 + (c - '0');
	}
	if (statusCode < 100 || statusCode > 599) {
		Fail("invalid HTTP status code");
		return;
	}

	response_ = HttpResponse{};
	response_.statusCode = statusCode;
	if (secondSpace != std::string::npos)
		response_.reason = statusLine.substr(secondSpace + 1);
	response_.headers.Clear();

	size_t pos = (lineEnd == std::string::npos) ? headerEnd : lineEnd + 2;
	while (pos < headerEnd) {
		size_t eol = buffer_.find("\r\n", pos);
		if (eol == std::string::npos || eol > headerEnd) eol = headerEnd;
		const std::string line = buffer_.substr(pos, eol - pos);
		if (!line.empty()) {
			const size_t colon = line.find(':');
			if (colon == std::string::npos) {
				Fail("malformed response header");
				return;
			}
			const std::string name  = StringTrimCopy(line.substr(0, colon));
			const std::string value = StringTrimCopy(line.substr(colon + 1));
			if (!IsValidToken(name) || !IsValidHeaderValue(value)) {
				Fail("invalid response header");
				return;
			}
			response_.headers.Add(name, value);
		}
		if (eol == headerEnd) break;
		pos = eol + 2;
	}

	bodyStart_     = headerEnd + 4;
	chunkPos_      = bodyStart_;
	headersParsed_ = true;

	// 100 Continue 等中间响应：丢弃后继续解析真正的响应。
	if (response_.statusCode >= 100 && response_.statusCode < 200) {
		if (response_.statusCode == 101) {
			Fail("switching protocols is not supported");
			return;
		}
		buffer_.erase(0, bodyStart_);
		response_      = HttpResponse{};
		bodyStart_     = 0;
		chunkPos_      = 0;
		headersParsed_ = false;
		chunked_       = false;
		contentLength_ = -1;
		ParseHeaders();
		return;
	}

	if (noBody_ || response_.statusCode == 204 || response_.statusCode == 304) {
		complete_ = true;
		return;
	}

	const std::string transferEncoding = Header("transfer-encoding");
	if (!transferEncoding.empty()) {
		bool chunked     = false;
		bool unsupported = false;
		size_t begin = 0;
		while (begin <= transferEncoding.size()) {
			size_t end = transferEncoding.find(',', begin);
			if (end == std::string::npos) end = transferEncoding.size();
			const std::string token = MakeLowerString(StringTrimCopy(transferEncoding.substr(begin, end - begin)));
			if (token == "chunked") chunked = true;
			else if (!token.empty() && token != "identity") unsupported = true;
			if (end == transferEncoding.size()) break;
			begin = end + 1;
		}
		if (unsupported) {
			Fail("unsupported transfer-encoding");
			return;
		}
		if (chunked) {
			chunked_ = true;
			return;
		}
	}

	const std::string contentLength = Header("content-length");
	if (!contentLength.empty()) {
		uint64_t length = 0;
		if (!StringToUInt64(StringTrimCopy(contentLength), length) || length > kMaxHttpBodyBytes) {
			Fail("invalid content-length");
			return;
		}
		contentLength_ = static_cast<long long>(length);
		if (contentLength_ == 0) complete_ = true;
	}
}

void HttpResponseParser::ParseBody() {
	if (complete_ || !error_.empty()) return;
	if (chunked_) {
		ParseChunked();
		return;
	}
	if (contentLength_ >= 0) {
		const size_t want = static_cast<size_t>(contentLength_);
		if (buffer_.size() - bodyStart_ >= want) {
			body_.assign(buffer_, bodyStart_, want);
			response_.body = body_;
			complete_      = true;
		}
		return;
	}
	if (buffer_.size() - bodyStart_ > kMaxHttpBodyBytes)
		Fail("response body too large");
}

void HttpResponseParser::ParseChunked() {
	for (;;) {
		const size_t eol = buffer_.find("\r\n", chunkPos_);
		if (eol == std::string::npos) {
			if (buffer_.size() - chunkPos_ > 1024) Fail("chunk size line too long");
			return;
		}

		std::string sizeLine = buffer_.substr(chunkPos_, eol - chunkPos_);
		const size_t semicolon = sizeLine.find(';');
		if (semicolon != std::string::npos) sizeLine.resize(semicolon);
		sizeLine = StringTrimCopy(sizeLine);

		uint64_t chunkSize = 0;
		if (!ParseHexUInt64(sizeLine, chunkSize)) {
			Fail("invalid chunk size");
			return;
		}
		chunkPos_ = eol + 2;

		if (chunkSize == 0) {
			for (;;) {
				const size_t trailerEnd = buffer_.find("\r\n", chunkPos_);
				if (trailerEnd == std::string::npos) {
					if (buffer_.size() - chunkPos_ > kMaxHttpHeaderBytes)
						Fail("chunk trailer too large");
					return;
				}
				const std::string trailer = buffer_.substr(chunkPos_, trailerEnd - chunkPos_);
				chunkPos_ = trailerEnd + 2;
				if (trailer.empty()) {
					response_.body = body_;
					complete_      = true;
					return;
				}
			}
		}

		if (chunkSize > kMaxHttpBodyBytes ||
			body_.size() > kMaxHttpBodyBytes - static_cast<size_t>(chunkSize)) {
			Fail("chunked body too large");
			return;
		}

		const size_t need = static_cast<size_t>(chunkSize);
		if (buffer_.size() - chunkPos_ < need + 2) return;

		body_.append(buffer_, chunkPos_, need);
		chunkPos_ += need;
		if (buffer_[chunkPos_] != '\r' || buffer_[chunkPos_ + 1] != '\n') {
			Fail("missing chunk terminator");
			return;
		}
		chunkPos_ += 2;
	}
}

bool HttpResponseParser::FinishOnClose() {
	if (complete_) return true;
	if (!error_.empty()) return false;
	if (!headersParsed_) {
		Fail("connection closed before response headers");
		return false;
	}
	if (chunked_) {
		Fail("connection closed in chunked response");
		return false;
	}
	if (contentLength_ >= 0) {
		const size_t want = static_cast<size_t>(contentLength_);
		if (buffer_.size() - bodyStart_ < want) {
			Fail("connection closed before full body");
			return false;
		}
		body_.assign(buffer_, bodyStart_, want);
		response_.body = body_;
		complete_      = true;
		return true;
	}
	if (buffer_.size() - bodyStart_ > kMaxHttpBodyBytes) {
		Fail("response body too large");
		return false;
	}
	body_.assign(buffer_, bodyStart_, buffer_.size() - bodyStart_);
	response_.body = body_;
	complete_      = true;
	return true;
}

// ---------------- 响应解压 ----------------
bool InflateBuffer(const std::string& input, int windowBits,
	std::string& output, std::string& error) {
	z_stream stream{};
	if (inflateInit2(&stream, windowBits) != Z_OK) {
		error = "zlib inflateInit2 failed";
		return false;
	}

	stream.next_in  = reinterpret_cast<Bytef*>(const_cast<char*>(input.data()));
	stream.avail_in = static_cast<uInt>(input.size());

	char buffer[16384];
	int result = Z_OK;
	while (result != Z_STREAM_END) {
		stream.next_out  = reinterpret_cast<Bytef*>(buffer);
		stream.avail_out = static_cast<uInt>(sizeof(buffer));
		result = inflate(&stream, Z_NO_FLUSH);

		if (result != Z_OK && result != Z_STREAM_END) {
			inflateEnd(&stream);
			error = "zlib inflate failed";
			return false;
		}

		const size_t produced = sizeof(buffer) - stream.avail_out;
		if (produced != 0) {
			if (output.size() > kMaxHttpBodyBytes - produced) {
				inflateEnd(&stream);
				error = "decompressed body too large";
				return false;
			}
			output.append(buffer, produced);
		}
		if (result == Z_OK && produced == 0 && stream.avail_in == 0) {
			inflateEnd(&stream);
			error = "truncated compressed body";
			return false;
		}
	}

	inflateEnd(&stream);
	return true;
}

bool InflateHttpBody(const std::string& input, const std::string& coding,
	std::string& output, std::string& error) {
	output.clear();
	if (coding == "gzip" || coding == "x-gzip") {
		if (!InflateBuffer(input, 15 + 32, output, error)) {
			error = "gzip decompression failed: " + error;
			return false;
		}
		return true;
	}
	if (coding == "deflate") {
		// HTTP "deflate" is ambiguous: try zlib-wrapped data first, then raw.
		std::string firstError;
		if (InflateBuffer(input, 15 + 32, output, firstError)) return true;
		output.clear();
		if (InflateBuffer(input, -15, output, error)) return true;
		error = "deflate decompression failed: " + firstError;
		return false;
	}
	error = "unsupported content-encoding: " + coding;
	return false;
}

bool DecompressResponse(HttpResponse& response, bool noBody, std::string& error) {	if (response.statusCode == 204 || response.statusCode == 304) return true;

	std::vector<std::string> codings;
	for (const std::string& value : response.headers.GetAll("Content-Encoding")) {
		size_t pos = 0;
		while (pos <= value.size()) {
			const size_t comma = value.find(',', pos);
			const std::string token = StringTrimCopy(value.substr(pos,
				comma == std::string::npos ? std::string::npos : comma - pos));
			if (!token.empty()) codings.push_back(MakeLowerString(token));
			if (comma == std::string::npos) break;
			pos = comma + 1;
		}
	}
	if (codings.empty()) return true;
	if (noBody) return true;
	if (response.body.empty()) {
		error = "compressed response has no body";
		return false;
	}

	std::string decoded = response.body;
	for (auto it = codings.rbegin(); it != codings.rend(); ++it) {
		if (*it == "identity") continue;
		std::string next;
		if (!InflateHttpBody(decoded, *it, next, error)) return false;
		decoded.swap(next);
	}

	response.body = std::move(decoded);
	response.headers.Remove("Content-Encoding");
	response.headers.Set("Content-Length", std::to_string(response.body.size()));
	return true;
}

// ---------------- 请求 chunked 解码 ----------------
bool DecodeChunkedBody(const std::string& input, std::string& body, std::string& error) {
	size_t pos = 0;
	for (;;) {
		const size_t lineEnd = input.find("\r\n", pos);
		if (lineEnd == std::string::npos) {
			error = "truncated chunked body";
			return false;
		}
		std::string line = input.substr(pos, lineEnd - pos);
		pos = lineEnd + 2;

		const size_t semicolon = line.find(';');
		if (semicolon != std::string::npos) line.resize(semicolon);
		line = StringTrimCopy(line);
		if (line.empty()) {
			error = "invalid chunk size";
			return false;
		}

		uint64_t chunkSize = 0;
		for (char c : line) {
			int digit = -1;
			if (c >= '0' && c <= '9') digit = c - '0';
			else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
			else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
			if (digit < 0 || chunkSize > ((std::numeric_limits<uint64_t>::max)() - static_cast<uint64_t>(digit)) / 16) {
				error = "invalid chunk size";
				return false;
			}
			chunkSize = chunkSize * 16 + static_cast<uint64_t>(digit);
		}

		if (chunkSize == 0) {
			// Consume optional trailers up to the final empty line.
			for (;;) {
				const size_t trailerEnd = input.find("\r\n", pos);
				if (trailerEnd == std::string::npos) {
					error = "truncated chunked trailers";
					return false;
				}
				const bool empty = (trailerEnd == pos);
				pos = trailerEnd + 2;
				if (empty) break;
			}
			return true;
		}

		if (chunkSize > kMaxHttpBodyBytes ||
			body.size() > kMaxHttpBodyBytes - static_cast<size_t>(chunkSize)) {
			error = "request body too large";
			return false;
		}
		if (input.size() - pos < static_cast<size_t>(chunkSize) + 2) {
			error = "truncated chunked body";
			return false;
		}
		body.append(input, pos, static_cast<size_t>(chunkSize));
		pos += static_cast<size_t>(chunkSize);
		if (input.compare(pos, 2, "\r\n") != 0) {
			error = "invalid chunk terminator";
			return false;
		}
		pos += 2;
	}
}

// ---------------- 请求组帧 ----------------
bool BuildHttpRequest(const HttpRequest& request, const HttpUrl& url,
	std::string& wire, std::string& error, bool absoluteTarget) {
	if (!IsValidToken(request.method)) {
		error = "invalid HTTP method";
		return false;
	}
	if (!IsValidTarget(url.target)) {
		error = "invalid URL target";
		return false;
	}

	bool hasHost = false;
	bool hasContentLength = false;
	bool hasTransferEncoding = false;
	bool hasUserAgent = false;
	bool hasAccept = false;
	bool hasAcceptEncoding = false;
	bool hasConnection = false;
	std::string contentLengthValue;
	std::string transferEncodingValue;

	for (const auto& header : request.headers.Items()) {
		if (!IsValidToken(header.first)) {
			error = "invalid request header name";
			return false;
		}
		if (!IsValidHeaderValue(header.second)) {
			error = "invalid request header value";
			return false;
		}
		if (StringEqualsIgnoreCase(header.first, "host")) hasHost = true;
		else if (StringEqualsIgnoreCase(header.first, "content-length")) {
			hasContentLength = true;
			contentLengthValue = header.second;
		}
		else if (StringEqualsIgnoreCase(header.first, "transfer-encoding")) {
			hasTransferEncoding = true;
			transferEncodingValue = header.second;
		}
		else if (StringEqualsIgnoreCase(header.first, "user-agent")) hasUserAgent = true;
		else if (StringEqualsIgnoreCase(header.first, "accept")) hasAccept = true;
		else if (StringEqualsIgnoreCase(header.first, "accept-encoding")) hasAcceptEncoding = true;
		else if (StringEqualsIgnoreCase(header.first, "connection")) hasConnection = true;
	}

	bool chunked = request.chunked;
	if (hasTransferEncoding) {
		if (!StringEqualsIgnoreCase(StringTrimCopy(transferEncodingValue), "chunked")) {
			error = "unsupported request transfer-encoding";
			return false;
		}
		chunked = true;
	}
	if (chunked && hasContentLength) {
		error = "content-length and transfer-encoding conflict";
		return false;
	}
	if (!chunked && hasContentLength) {
		uint64_t length = 0;
		if (!StringToUInt64(StringTrimCopy(contentLengthValue), length) || length != request.body.size()) {
			error = "content-length does not match body size";
			return false;
		}
	}

	wire.clear();
	wire.reserve(request.method.size() + url.target.size() + request.body.size() + 256);
	wire += request.method;
	wire += ' ';
	wire += absoluteTarget
		? (url.scheme + "://" + url.hostHeader + url.target)
		: url.target;
	wire += " HTTP/1.1\r\n";

	for (const auto& header : request.headers.Items()) {
		wire += header.first;
		wire += ": ";
		wire += header.second;
		wire += "\r\n";
	}
	if (!hasHost) {
		wire += "Host: ";
		wire += url.hostHeader;
		wire += "\r\n";
	}
	if (!hasUserAgent) wire += "User-Agent: nbase-http/1.0\r\n";
	if (!hasAccept) wire += "Accept: */*\r\n";
	if (!hasAcceptEncoding) wire += "Accept-Encoding: gzip, deflate\r\n";
	if (!hasConnection) wire += "Connection: close\r\n";
	if (chunked) {
		if (!hasTransferEncoding) wire += "Transfer-Encoding: chunked\r\n";
	} else if (!request.body.empty() && !hasContentLength) {
		wire += "Content-Length: ";
		wire += std::to_string(request.body.size());
		wire += "\r\n";
	}
	wire += "\r\n";

	if (chunked) {
		size_t offset = 0;
		while (offset < request.body.size()) {
			const size_t chunk = (std::min)(static_cast<size_t>(16 * 1024),
				request.body.size() - offset);
			wire += StringToHex(chunk);
			wire += "\r\n";
			wire.append(request.body.data() + offset, chunk);
			wire += "\r\n";
			offset += chunk;
		}
		wire += "0\r\n\r\n";
	} else {
		wire += request.body;
	}
	return true;
}

// ---------------- 重定向 ----------------
bool ResolveRedirectUrl(const std::string& baseUrl, const std::string& location, std::string& out) {
	const std::string target = StringTrimCopy(location);
	if (target.empty() || !IsValidTarget(target)) return false;

	HttpUrl base;
	if (!ParseHttpUrl(baseUrl, base)) return false;

	if (StringStartsWithNoCase(target, "http://") || StringStartsWithNoCase(target, "https://")) {
		out = target;
	}
	else if (target.size() >= 2 && target[0] == '/' && target[1] == '/') {
		out = base.scheme + ":" + target;
	}
	else if (target[0] == '#') {
		out = base.scheme + "://" + base.hostHeader + base.target;
	}
	else if (target[0] == '?') {
		std::string basePath = base.target;
		const size_t query = basePath.find('?');
		if (query != std::string::npos) basePath.resize(query);
		out = base.scheme + "://" + base.hostHeader + basePath + target;
	}
	else if (target[0] == '/') {
		out = base.scheme + "://" + base.hostHeader + target;
	}
	else {
		std::string basePath = base.target;
		const size_t query = basePath.find('?');
		if (query != std::string::npos) basePath.resize(query);
		const size_t slash = basePath.rfind('/');
		const std::string directory = (slash == std::string::npos) ? "/" : basePath.substr(0, slash + 1);
		out = base.scheme + "://" + base.hostHeader + directory + target;
	}

	HttpUrl parsed;
	return ParseHttpUrl(out, parsed);
}

// ---------------- 原始字节连接 ----------------
// HTTP 是裸字节流，不使用 CustomConnection 默认的 4 字节长度前缀。
class HttpRawConnection final : public CustomConnection {
public:
	using DataFn = std::function<void(const BYTE*, size_t)>;

	HttpRawConnection(SOCKET sock, DataFn onData)
		: CustomConnection(sock, SocketConnectionRole::CLIENT)
		, onData_(std::move(onData)) {}

protected:
	std::unique_ptr<SocketSendContext> EncodeMessage(const BYTE* data, size_t size) override {
		return MakeSendContext(data, size);  // 不加长度前缀
	}
	bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override {
		if (onData_ && ctx && ctx->buffer && bytes != 0)
			onData_(ctx->buffer, bytes);
		return true;
	}

private:
	DataFn onData_;
};

// ---------------- 同步 HTTP 会话 ----------------
class HttpSession final : public CustomClient {
public:
	HttpSession(UINT32 ip, UINT16 port, std::string request, bool noBody,
		std::string host, uint16_t targetPort, bool useTls,
		TlsClientOptions tlsOptions, ProxyOptions proxy)
		: ip_(ip)
		, port_(port)
		, request_(std::move(request))
		, parser_(noBody)
		, host_(std::move(host))
		, targetPort_(targetPort)
		, useTls_(useTls)
		, tlsOptions_(std::move(tlsOptions))
		, proxy_(std::move(proxy)) {
		AttachEvent([this](CustomSocket* obj, SocketEventType type) {
			return OnClientEvent(obj, type);
		});
	}

	bool Run(int timeoutMs, HttpResponse& response, std::string& error);

protected:
	std::unique_ptr<CustomConnection> OnConnected() override;

private:
	bool OnClientEvent(CustomSocket* obj, SocketEventType type);
	bool OnConnectionEvent(CustomSocket* obj, SocketEventType type);
	void OnRaw(const BYTE* data, size_t size);
	void StartTls();
	void StartProxy();
	void StartHttpProxyConnect();
	void StartSocks5();
	bool SendSocks5Connect();
	void ProcessProxyData(const BYTE* data, size_t size);
	void ProxyDone();
	void SendRequest();
	bool SendCiphertext(const std::string& data);
	bool SendHttpRequest();
	bool FlushPendingRequest();
	void Finish(bool success, std::string error);

	UINT32       ip_   = 0;
	UINT16       port_ = 0;
	std::string  request_;
	HttpResponseParser parser_;

	std::string       host_;
	uint16_t          targetPort_ = 0;
	bool              useTls_ = false;
	TlsClientOptions  tlsOptions_;
	ProxyOptions      proxy_;
	std::unique_ptr<TlsClient> tls_;
	bool              requestSent_ = false;
	std::string       pendingRequest_;
	bool              proxyDone_ = false;
	std::string       proxyBuffer_;
	int               socksState_ = 0;

	std::mutex              mtx_;
	std::condition_variable cv_;
	std::atomic<bool>       finished_{ false };
	bool                    done_    = false;
	bool                    success_ = false;
	std::string             error_;
	HttpResponse            response_;
};

std::unique_ptr<CustomConnection> HttpSession::OnConnected() {
	auto conn = std::make_unique<HttpRawConnection>(Socketobject,
		[this](const BYTE* data, size_t size) { OnRaw(data, size); });
	HttpRawConnection* raw = conn.get();
	conn->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
		return OnConnectionEvent(raw, type);
	});
	return conn;
}

bool HttpSession::OnClientEvent(CustomSocket* obj, SocketEventType type) {
	if (obj != this) return true;
	if (type == SocketEventType::CONNECTED) {
		StartProxy();
	}
	else if (type == SocketEventType::ERROR_OCCUR) {
		Finish(false, "connect or I/O error");
	}
	else if (type == SocketEventType::SOCKET_CLOSED) {
		Finish(false, "client closed");
	}
	return true;
}

bool HttpSession::OnConnectionEvent(CustomSocket* obj, SocketEventType type) {
	(void)obj;
	if (type == SocketEventType::DISCONNECTED) {
		parser_.FinishOnClose();
		if (parser_.complete())
			Finish(true, std::string());
		else
			Finish(false, parser_.error().empty() ? "connection closed" : parser_.error());
	}
	else if (type == SocketEventType::ERROR_OCCUR) {
		Finish(false, "connection error");
	}
	else if (type == SocketEventType::SEND_ERROR) {
		Finish(false, "send error");
	}
	return true;
}

void HttpSession::OnRaw(const BYTE* data, size_t size) {
	if (finished_.load()) return;
	if (proxy_.IsSet() && !proxyDone_) {
		ProcessProxyData(data, size);
		return;
	}

	if (useTls_) {
		if (!tls_) {
			Finish(false, "TLS not started");
			return;
		}

		TlsIoResult result;
		if (!tls_->Feed(data, size, result)) {
			Finish(false, result.error.empty() ? "TLS read failed" : result.error);
			return;
		}
		if (!result.outbound.empty() && !SendCiphertext(result.outbound)) return;
		if (result.handshakeDone && !requestSent_ && !SendHttpRequest()) return;
		if (!pendingRequest_.empty() && !FlushPendingRequest()) return;

		if (!result.plaintext.empty()) {
			parser_.Feed(result.plaintext.data(), result.plaintext.size());
		}
		if (result.closed) parser_.FinishOnClose();

		if (parser_.complete()) {
			Finish(true, std::string());
		}
		else if (!parser_.error().empty()) {
			Finish(false, parser_.error());
		}
		else if (result.closed) {
			Finish(false, "connection closed");
		}
		return;
	}

	parser_.Feed(reinterpret_cast<const char*>(data), size);
	if (parser_.complete()) {
		Finish(true, std::string());
	}
	else if (!parser_.error().empty()) {
		Finish(false, parser_.error());
	}
}

void HttpSession::StartProxy() {
	if (!proxy_.IsSet()) {
		ProxyDone();
		return;
	}
	if (proxy_.type == kProxyTypeSocks5) {
		StartSocks5();
		return;
	}
	if (proxy_.type != kProxyTypeHttp11) {
		Finish(false, "unsupported proxy type");
		return;
	}
	if (useTls_) {
		StartHttpProxyConnect();
		return;
	}
	// Plain HTTP through an HTTP proxy: the request line is absolute-form;
	// no CONNECT handshake is needed.
	ProxyDone();
}

void HttpSession::ProxyDone() {
	if (proxyDone_) return;
	proxyDone_ = true;
	if (useTls_) StartTls();
	else SendRequest();
}

void HttpSession::StartHttpProxyConnect() {
	std::string authority = host_ + ":" + std::to_string(targetPort_);
	std::string request = "CONNECT " + authority + " HTTP/1.1\r\n"
		"Host: " + authority + "\r\n";
	if (!proxy_.username.empty()) {
		std::string basic;
		if (Base64Encode(proxy_.username + ":" + proxy_.password, &basic))
			request += "Proxy-Authorization: Basic " + basic + "\r\n";
	}
	request += "\r\n";
	if (!SendCiphertext(request)) return;
	proxyBuffer_.clear();
}

void HttpSession::StartSocks5() {
	std::string greeting;
	greeting.push_back(static_cast<char>(0x05));
	if (proxy_.username.empty()) {
		greeting.push_back(static_cast<char>(0x01));
		greeting.push_back(static_cast<char>(0x00));
	} else {
		greeting.push_back(static_cast<char>(0x02));
		greeting.push_back(static_cast<char>(0x00));
		greeting.push_back(static_cast<char>(0x02));
	}
	if (!SendCiphertext(greeting)) return;
	proxyBuffer_.clear();
	socksState_ = 0;
}

bool HttpSession::SendSocks5Connect() {
	if (host_.size() > 255) {
		Finish(false, "SOCKS5 target host too long");
		return false;
	}
	std::string request;
	request.push_back(static_cast<char>(0x05));
	request.push_back(static_cast<char>(0x01));
	request.push_back(static_cast<char>(0x00));
	request.push_back(static_cast<char>(0x03));
	request.push_back(static_cast<char>(host_.size()));
	request += host_;
	request.push_back(static_cast<char>((targetPort_ >> 8) & 0xFF));
	request.push_back(static_cast<char>(targetPort_ & 0xFF));
	return SendCiphertext(request);
}

void HttpSession::ProcessProxyData(const BYTE* data, size_t size) {
	proxyBuffer_.append(reinterpret_cast<const char*>(data), size);

	if (proxy_.type == kProxyTypeHttp11) {
		const size_t end = proxyBuffer_.find("\r\n\r\n");
		if (end == std::string::npos) {
			if (proxyBuffer_.size() > 64 * 1024)
				Finish(false, "proxy response too large");
			return;
		}
		const std::string head = proxyBuffer_.substr(0, end);
		const size_t lineEnd = head.find("\r\n");
		const std::string statusLine = lineEnd == std::string::npos
			? head : head.substr(0, lineEnd);
		const size_t firstSpace = statusLine.find(' ');
		if (firstSpace == std::string::npos) {
			Finish(false, "invalid proxy status");
			return;
		}
		const int status = std::atoi(statusLine.c_str() + firstSpace + 1);
		if (status < 200 || status >= 300) {
			Finish(false, "proxy CONNECT failed: " + statusLine);
			return;
		}
		proxyBuffer_.erase(0, end + 4);
		ProxyDone();
		return;
	}

	if (proxy_.type != kProxyTypeSocks5) {
		Finish(false, "unsupported proxy type");
		return;
	}

	for (;;) {
		if (socksState_ == 0) {
			if (proxyBuffer_.size() < 2) return;
			const unsigned char version = static_cast<unsigned char>(proxyBuffer_[0]);
			const unsigned char method = static_cast<unsigned char>(proxyBuffer_[1]);
			proxyBuffer_.erase(0, 2);
			if (version != 0x05) {
				Finish(false, "invalid SOCKS5 version");
				return;
			}
			if (method == 0x00) {
				if (!SendSocks5Connect()) return;
				socksState_ = 2;
			} else if (method == 0x02 && !proxy_.username.empty()) {
				if (proxy_.username.size() > 255 || proxy_.password.size() > 255) {
					Finish(false, "SOCKS5 credentials too long");
					return;
				}
				std::string auth;
				auth.push_back(static_cast<char>(0x01));
				auth.push_back(static_cast<char>(proxy_.username.size()));
				auth += proxy_.username;
				auth.push_back(static_cast<char>(proxy_.password.size()));
				auth += proxy_.password;
				if (!SendCiphertext(auth)) return;
				socksState_ = 1;
			} else {
				Finish(false, "SOCKS5 method rejected");
				return;
			}
		} else if (socksState_ == 1) {
			if (proxyBuffer_.size() < 2) return;
			const unsigned char status = static_cast<unsigned char>(proxyBuffer_[1]);
			proxyBuffer_.erase(0, 2);
			if (status != 0x00) {
				Finish(false, "SOCKS5 authentication failed");
				return;
			}
			if (!SendSocks5Connect()) return;
			socksState_ = 2;
		} else if (socksState_ == 2) {
			if (proxyBuffer_.size() < 4) return;
			if (static_cast<unsigned char>(proxyBuffer_[0]) != 0x05) {
				Finish(false, "invalid SOCKS5 connect response");
				return;
			}
			if (static_cast<unsigned char>(proxyBuffer_[1]) != 0x00) {
				Finish(false, "SOCKS5 connect rejected");
				return;
			}
			const unsigned char atyp = static_cast<unsigned char>(proxyBuffer_[3]);
			size_t addressLength = 0;
			if (atyp == 0x01) addressLength = 4;
			else if (atyp == 0x04) addressLength = 16;
			else if (atyp == 0x03) {
				if (proxyBuffer_.size() < 5) return;
				addressLength = static_cast<unsigned char>(proxyBuffer_[4]);
			} else {
				Finish(false, "invalid SOCKS5 address type");
				return;
			}
			const size_t header = atyp == 0x03 ? 5 : 4;
			const size_t total = header + addressLength + 2;
			if (proxyBuffer_.size() < total) return;
			proxyBuffer_.erase(0, total);
			ProxyDone();
			return;
		}
	}
}

void HttpSession::StartTls() {
	tls_.reset(new TlsClient(tlsOptions_));
	TlsIoResult result;
	if (!tls_->Start(host_, result)) {
		Finish(false, result.error.empty() ? "TLS start failed" : result.error);
		return;
	}
	if (!result.outbound.empty() && !SendCiphertext(result.outbound)) return;
	if (result.handshakeDone && !SendHttpRequest()) return;
}

void HttpSession::SendRequest() {
	if (requestSent_) return;
	requestSent_ = true;

	CustomConnection* connection = GetConnection();
	if (!connection) {
		Finish(false, "no connection");
		return;
	}

	size_t offset = 0;
	while (offset < request_.size()) {
		const size_t chunk = (std::min)(kMaxTcpMessage, request_.size() - offset);
		if (!connection->Send(reinterpret_cast<const BYTE*>(request_.data() + offset), chunk)) {
			Finish(false, "request send failed");
			return;
		}
		offset += chunk;
	}
}

bool HttpSession::SendCiphertext(const std::string& data) {
	if (data.empty()) return true;

	CustomConnection* connection = GetConnection();
	if (!connection) {
		Finish(false, "no connection");
		return false;
	}

	size_t offset = 0;
	while (offset < data.size()) {
		const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
		if (!connection->Send(reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
			Finish(false, "TLS send failed");
			return false;
		}
		offset += chunk;
	}
	return true;
}

bool HttpSession::SendHttpRequest() {
	if (requestSent_) return true;
	requestSent_ = true;

	TlsIoResult result;
	if (!tls_->Write(request_.data(), request_.size(), result)) {
		Finish(false, result.error.empty() ? "TLS write failed" : result.error);
		return false;
	}
	if (!result.outbound.empty() && !SendCiphertext(result.outbound)) return false;
	if (result.consumed < request_.size()) {
		pendingRequest_.assign(request_.data() + result.consumed,
			request_.size() - result.consumed);
	}
	if (result.closed) {
		Finish(false, "TLS connection closed");
		return false;
	}
	return true;
}

bool HttpSession::FlushPendingRequest() {
	if (pendingRequest_.empty()) return true;

	TlsIoResult result;
	if (!tls_->Write(pendingRequest_.data(), pendingRequest_.size(), result)) {
		Finish(false, result.error.empty() ? "TLS write failed" : result.error);
		return false;
	}
	if (!result.outbound.empty() && !SendCiphertext(result.outbound)) return false;
	if (result.consumed != 0) pendingRequest_.erase(0, result.consumed);
	if (result.closed) {
		Finish(false, "TLS connection closed");
		return false;
	}
	return true;
}

void HttpSession::Finish(bool success, std::string error) {
	std::lock_guard<std::mutex> lk(mtx_);
	if (done_) return;
	done_ = true;
	finished_.store(true);
	success_ = success;
	if (success)
		response_ = parser_.response();
	else
		error_ = std::move(error);
	cv_.notify_all();
}

bool HttpSession::Run(int timeoutMs, HttpResponse& response, std::string& error) {
	if (timeoutMs <= 0) timeoutMs = kDefaultTimeoutMs;

	if (!SetServer(ip_, port_)) {
		error = "invalid server address";
		return false;
	}
	if (!Start()) {
		error = "start failed";
		Stop();
		return false;
	}

	std::unique_lock<std::mutex> lk(mtx_);
	const bool signaled = cv_.wait_for(lk, std::chrono::milliseconds(timeoutMs),
		[this] { return done_; });
	if (!signaled) {
		lk.unlock();
		Stop();
		lk.lock();
		if (done_ && success_) {  // 超时与成功完成同时发生
			response = response_;
			error.clear();
			return true;
		}
		error = "timeout";
		return false;
	}

	response = response_;
	error    = error_;
	const bool ok = success_;
	lk.unlock();
	Stop();
	return ok;
}

bool ExecuteOnce(const HttpRequest& request, HttpResponse& response) {
	response = HttpResponse{};

	HttpUrl url;
	if (!ParseHttpUrl(request.url, url)) {
		response.error = "invalid or unsupported URL";
		return false;
	}

	UINT32 ip   = 0;
	UINT16 port = 0;
	std::string connectHost = url.host;
	uint16_t connectPort = url.port;
	ProxyOptions proxy = request.proxy;
	if (proxy.IsSet()) {
		connectHost = proxy.host;
		connectPort = proxy.port;
		if (StringStartsWithNoCase(connectHost, "http://")) connectHost = connectHost.substr(7);
		else if (StringStartsWithNoCase(connectHost, "https://")) connectHost = connectHost.substr(8);
		const size_t slash = connectHost.find('/');
		if (slash != std::string::npos) connectHost.resize(slash);
	}
	std::string resolveError;
	if (!AnalyzeNetDomain(connectHost + ":" + std::to_string(connectPort), ip, port, &resolveError)) {
		response.error = "host resolve failed: " + resolveError;
		return false;
	}

	HttpRequest attempt = request;
	if (proxy.type == kProxyTypeHttp11 && !proxy.username.empty()) {
		std::string basic;
		if (Base64Encode(proxy.username + ":" + proxy.password, &basic))
			attempt.headers.Set("Proxy-Authorization", "Basic " + basic);
	}

	std::string wire;
	std::string error;
	const bool useTls = StringEqualsIgnoreCase(url.scheme, "https");
	const bool absoluteTarget = proxy.type == kProxyTypeHttp11 && !useTls;
	if (!BuildHttpRequest(attempt, url, wire, error, absoluteTarget)) {
		response.error = error;
		return false;
	}

	const bool noBody = StringEqualsIgnoreCase(request.method, "HEAD");

	TlsClientOptions tlsOptions;
	tlsOptions.verifyPeer = request.verifyPeer;
	tlsOptions.caFile     = request.caFile;
	tlsOptions.caPath     = request.caPath;

	HttpSession session(ip, port, std::move(wire), noBody,
		url.host, url.port, useTls, std::move(tlsOptions), proxy);
	if (!session.Run(request.timeoutMs, response, response.error)) return false;

	if (request.autoDecompress) {
		std::string decompressError;
		if (!DecompressResponse(response, noBody, decompressError)) {
			response.error = decompressError;
			return false;
		}
	}
	return true;
}

}  // namespace

// ============================ HttpHeaders ============================
HttpHeaders::HttpHeaders() {
	ApplyPreset(Preset::Request);
}

HttpHeaders::HttpHeaders(Preset preset) {
	ApplyPreset(preset);
}

void HttpHeaders::Clear() {
	headers_.clear();
}

void HttpHeaders::ApplyPreset(Preset preset) {
	headers_.clear();
	switch (preset) {
	case Preset::Empty:
		break;
	case Preset::Request:
		Add("User-Agent", "nbase-http/1.0");
		Add("Accept", "*/*");
		Add("Accept-Encoding", "gzip, deflate");
		Add("Connection", "close");
		break;
	case Preset::JsonRequest:
		ApplyPreset(Preset::Request);
		Add("Content-Type", "application/json");
		break;
	case Preset::FormRequest:
		ApplyPreset(Preset::Request);
		Add("Content-Type", "application/x-www-form-urlencoded");
		break;
	case Preset::Response:
		Add("Connection", "close");
		break;
	}
}

bool HttpHeaders::Load(const std::string& text) {
	HttpHeaders parsed(Preset::Empty);
	std::string currentName;
	std::string currentValue;
	bool hasCurrent = false;

	size_t pos = 0;
	while (pos < text.size()) {
		size_t lineEnd = text.find('\n', pos);
		std::string line;
		if (lineEnd == std::string::npos) {
			line = text.substr(pos);
			pos  = text.size();
		}
		else {
			line = text.substr(pos, lineEnd - pos);
			pos  = lineEnd + 1;
			if (!line.empty() && line.back() == '\r') line.pop_back();
		}
		if (line.empty()) break;  // 头块结束，忽略后续正文 
		if (line[0] == ' ' || line[0] == '\t') {
			if (!hasCurrent) return false;
			const std::string continuation = StringTrimCopy(line);
			if (!IsValidHeaderValue(continuation)) return false;
			currentValue += ' ';
			currentValue += continuation;
			continue;
		}

		if (hasCurrent) {
			if (!IsValidToken(currentName) || !IsValidHeaderValue(currentValue)) return false;
			parsed.Add(currentName, currentValue);
			hasCurrent = false;
		}

		const size_t colon = line.find(':');
		if (colon == std::string::npos) return false;
		currentName  = StringTrimCopy(line.substr(0, colon));
		currentValue = StringTrimCopy(line.substr(colon + 1));
		if (!IsValidToken(currentName) || !IsValidHeaderValue(currentValue)) return false;
		hasCurrent = true;
	}

	if (hasCurrent) {
		if (!IsValidToken(currentName) || !IsValidHeaderValue(currentValue)) return false;
		parsed.Add(currentName, currentValue);
	}

	*this = std::move(parsed);
	return true;
}

bool HttpHeaders::Load(const std::wstring& text) {
	const std::string utf8 = UTF16ToUTF8(text);
	if (utf8.empty() && !text.empty()) return false;
	return Load(utf8);
}

std::string HttpHeaders::ToString(bool crlf) const {
	const char* eol = crlf ? "\r\n" : "\n";
	std::string result;
	for (const auto& header : headers_) {
		result += header.first;
		result += ": ";
		result += header.second;
		result += eol;
	}
	//if (!result.empty()) {
	//	result.resize(result.size() - (crlf ? 2 : 1));
	//}
	return result;
}

std::wstring HttpHeaders::ToWString(bool crlf) const {
	return UTF8ToUTF16(ToString(crlf));
}

bool HttpHeaders::Has(const std::string& name) const {
	for (const auto& header : headers_) {
		if (StringEqualsIgnoreCase(header.first, name)) return true;
	}
	return false;
}

std::string HttpHeaders::Get(const std::string& name) const {
	for (const auto& header : headers_) {
		if (StringEqualsIgnoreCase(header.first, name)) return header.second;
	}
	return std::string();
}

std::vector<std::string> HttpHeaders::GetAll(const std::string& name) const {
	std::vector<std::string> values;
	for (const auto& header : headers_) {
		if (StringEqualsIgnoreCase(header.first, name)) values.push_back(header.second);
	}
	return values;
}

void HttpHeaders::Set(const std::string& name, const std::string& value) {
	if (!IsValidToken(name) || !IsValidHeaderValue(value)) return;
	Remove(name);
	headers_.emplace_back(name, value);
}

void HttpHeaders::Add(const std::string& name, const std::string& value) {
	if (!IsValidToken(name) || !IsValidHeaderValue(value)) return;
	headers_.emplace_back(name, value);
}

bool HttpHeaders::Remove(const std::string& name) {
	const size_t before = headers_.size();
	headers_.erase(std::remove_if(headers_.begin(), headers_.end(),
		[&name](const std::pair<std::string, std::string>& header) {
			return StringEqualsIgnoreCase(header.first, name);
		}), headers_.end());
	return headers_.size() != before;
}

// ============================ URL / 请求 / 响应 ============================
bool ParseHttpUrl(const std::string& url, HttpUrl& out) {
	out = HttpUrl{};

	const size_t schemeEnd = url.find("://");
	if (schemeEnd == std::string::npos) return false;
	const std::string scheme = MakeLowerString(url.substr(0, schemeEnd));
	if (scheme != "http" && scheme != "https") return false;
	const uint16_t defaultPort = (scheme == "https") ? 443 : 80;

	const std::string rest = url.substr(schemeEnd + 3);
	const size_t authorityEnd = rest.find_first_of("/?#");
	const std::string authority = rest.substr(0, authorityEnd);
	std::string path = (authorityEnd == std::string::npos) ? std::string() : rest.substr(authorityEnd);

	const size_t fragment = path.find('#');
	if (fragment != std::string::npos) path.resize(fragment);

	if (authority.empty() || authority.find('@') != std::string::npos) return false;
	if (authority[0] == '[') return false;  // 不支持 IPv6

	std::string host;
	uint16_t port = defaultPort;
	const size_t colon = authority.find(':');
	if (colon != std::string::npos) {
		if (authority.find(':', colon + 1) != std::string::npos) return false;
		host = authority.substr(0, colon);
		if (!ParsePort(authority.substr(colon + 1), port)) return false;
	}
	else {
		host = authority;
	}
	if (!IsValidHost(host)) return false;

	if (path.empty()) path = "/";
	else if (path[0] == '?') path = "/" + path;
	else if (path[0] != '/') return false;
	if (!IsValidTarget(path)) return false;

	out.scheme     = scheme;
	out.host       = host;
	out.port       = port;
	out.target     = path;
	out.hostHeader = host;
	if (port != defaultPort) {
		out.hostHeader += ':';
		out.hostHeader += std::to_string(port);
	}
	return true;
}

std::string HttpRequest::ToString() const {
	HttpUrl parsedUrl;
	if (!ParseHttpUrl(this->url, parsedUrl)) return std::string();
	std::string wire;
	std::string error;
	if (!BuildHttpRequest(*this, parsedUrl, wire, error, false)) return std::string();
	return wire;
}

std::wstring HttpRequest::ToWString() const {
	return UTF8ToUTF16(ToString());
}

bool HttpRequest::Load(const std::string& raw, std::string* errorText) {
	const size_t headerEnd = raw.find("\r\n\r\n");
	if (headerEnd == std::string::npos) {
		if (errorText) *errorText = "missing request header terminator";
		return false;
	}
	const size_t lineEnd = raw.find("\r\n");
	if (lineEnd == std::string::npos || lineEnd > headerEnd) {
		if (errorText) *errorText = "missing request line";
		return false;
	}

	const std::string requestLine = raw.substr(0, lineEnd);
	const size_t firstSpace  = requestLine.find(' ');
	const size_t secondSpace = (firstSpace == std::string::npos) ? std::string::npos
		: requestLine.find(' ', firstSpace + 1);
	if (firstSpace == std::string::npos || secondSpace == std::string::npos) {
		if (errorText) *errorText = "invalid request line";
		return false;
	}

	const std::string parsedMethod = requestLine.substr(0, firstSpace);
	const std::string target = requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);
	const std::string version = requestLine.substr(secondSpace + 1);
	if (!IsValidToken(parsedMethod) || !IsValidTarget(target) || !StringStartsWithNoCase(version, "HTTP/")) {
		if (errorText) *errorText = "invalid request line";
		return false;
	}

	HttpHeaders parsedHeaders(HttpHeaders::Preset::Empty);
	const std::string headerBlock = raw.substr(lineEnd + 2, headerEnd - (lineEnd + 2));
	if (!parsedHeaders.Load(headerBlock)) {
		if (errorText) *errorText = "invalid request headers";
		return false;
	}
	bool chunked = false;
	const std::string transferEncoding = parsedHeaders.Get("Transfer-Encoding");
	if (!transferEncoding.empty()) {
		if (!StringEqualsIgnoreCase(StringTrimCopy(transferEncoding), "chunked")) {
			if (errorText) *errorText = "unsupported request transfer-encoding";
			return false;
		}
		chunked = true;
	}

	uint64_t contentLength = 0;
	const std::string contentLengthText = parsedHeaders.Get("Content-Length");
	const bool hasContentLength = !contentLengthText.empty();
	if (chunked && hasContentLength) {
		if (errorText) *errorText = "content-length and transfer-encoding conflict";
		return false;
	}
	if (hasContentLength && !StringToUInt64(StringTrimCopy(contentLengthText), contentLength)) {
		if (errorText) *errorText = "invalid content-length";
		return false;
	}

	std::string parsedBody;
	const size_t bodyStart = headerEnd + 4;
	if (chunked) {
		std::string decodeError;
		if (!DecodeChunkedBody(raw.substr(bodyStart), parsedBody, decodeError)) {
			if (errorText) *errorText = decodeError;
			return false;
		}
	}
	else if (hasContentLength) {
		if (contentLength > raw.size() - bodyStart) {
			if (errorText) *errorText = "truncated request body";
			return false;
		}
		parsedBody.assign(raw, bodyStart, static_cast<size_t>(contentLength));
	}

	const std::string host = parsedHeaders.Get("Host");
	std::string parsedUrl;
	if (StringStartsWithNoCase(target, "http://") || StringStartsWithNoCase(target, "https://")) {
		parsedUrl = target;
	}
	else if (!host.empty()) {
		parsedUrl = "http://" + host + target;
	}
	else {
		if (errorText) *errorText = "Host header is required";
		return false;
	}

	HttpUrl urlCheck;
	if (!ParseHttpUrl(parsedUrl, urlCheck)) {
		if (errorText) *errorText = "invalid request URL";
		return false;
	}

	method  = parsedMethod;
	url     = parsedUrl;
	headers = std::move(parsedHeaders);
	body    = std::move(parsedBody);
	this->chunked = chunked;
	if (errorText) errorText->clear();
	return true;
}

bool HttpRequest::Load(const std::wstring& raw, std::string* errorText) {
	const std::string utf8 = UTF16ToUTF8(raw);
	if (utf8.empty() && !raw.empty()) {
		if (errorText) *errorText = "invalid wide request text";
		return false;
	}
	return Load(utf8, errorText);
}

std::string HttpResponse::GetHeader(const std::string& name) const {
	return headers.Get(name);
}

std::vector<std::string> HttpResponse::GetHeaders(const std::string& name) const {
	return headers.GetAll(name);
}

bool HttpResponse::Load(const std::string& raw, std::string* errorText, bool noBody) {
	*this = HttpResponse{};
	HttpResponseParser parser(noBody);
	parser.Feed(raw.data(), raw.size());
	if (!parser.complete()) parser.FinishOnClose();
	if (parser.complete()) {
		*this = parser.response();
		if (errorText) errorText->clear();
		return true;
	}
	error = parser.error();
	if (errorText) *errorText = error;
	return false;
}

bool HttpResponse::Load(const std::wstring& raw, std::string* errorText, bool noBody) {
	const std::string utf8 = UTF16ToUTF8(raw);
	if (utf8.empty() && !raw.empty()) {
		*this = HttpResponse{};
		error = "invalid wide response text";
		if (errorText) *errorText = error;
		return false;
	}
	return Load(utf8, errorText, noBody);
}

std::string HttpResponse::ToString() const {
	if (statusCode <= 0) return std::string();
	std::string result = "HTTP/1.1 ";
	result += std::to_string(statusCode);
	if (!reason.empty()) {
		result += ' ';
		result += reason;
	}
	result += "\r\n";
	result += headers.ToString();
	result += "\r\n";
	result += body;
	return result;
}

std::wstring HttpResponse::ToWString() const {
	return UTF8ToUTF16(ToString());
}

// ============================ HttpConnection ============================
HttpConnection::HttpConnection()
	: defaultHeaders_(HttpHeaders::Preset::Request) {}

HttpConnection::HttpConnection(const HttpHeaders& defaultHeaders)
	: defaultHeaders_(defaultHeaders) {}

HttpConnection::~HttpConnection() = default;

void HttpConnection::SetDefaultHeaders(const HttpHeaders& headers) {
	defaultHeaders_ = headers;
}

bool HttpConnection::Execute(const HttpRequest& request, HttpResponse& response) {
	HttpRequest current = request;
	if (!current.proxy.IsSet() && proxy_.IsSet()) current.proxy = proxy_;
	for (const auto& header : defaultHeaders_.Items()) {
		if (!current.headers.Has(header.first))
			current.headers.Add(header.first, header.second);
	}
	if (current.timeoutMs <= 0) current.timeoutMs = kDefaultTimeoutMs;

	const auto deadline = std::chrono::steady_clock::now() +
		std::chrono::milliseconds(current.timeoutMs);
	int redirectCount = 0;

	for (;;) {
		const int remaining = RemainingMs(deadline);
		if (remaining <= 0) {
			response = HttpResponse{};
			response.error = "timeout";
			return false;
		}

		HttpRequest attempt = current;
		attempt.timeoutMs = remaining;

		HttpResponse currentResponse;
		if (!ExecuteOnce(attempt, currentResponse)) {
			response = std::move(currentResponse);
			return false;
		}

		if (!current.followRedirects || !IsRedirectStatus(currentResponse.statusCode)) {
			response = std::move(currentResponse);
			return true;
		}

		const std::string location = currentResponse.headers.Get("Location");
		if (location.empty()) {
			response = std::move(currentResponse);
			return true;
		}
		if (redirectCount >= current.maxRedirects) {
			response = std::move(currentResponse);
			response.error = "too many redirects";
			return false;
		}

		std::string nextUrl;
		if (!ResolveRedirectUrl(current.url, location, nextUrl)) {
			response = std::move(currentResponse);
			response.error = "invalid redirect location";
			return false;
		}

		HttpUrl oldUrl;
		HttpUrl newUrl;
		const bool crossHost = ParseHttpUrl(current.url, oldUrl) && ParseHttpUrl(nextUrl, newUrl) &&
			(!StringEqualsIgnoreCase(oldUrl.host, newUrl.host) || oldUrl.port != newUrl.port);

		++redirectCount;

		const int status = currentResponse.statusCode;
		if (status == 303 && !StringEqualsIgnoreCase(current.method, "HEAD")) {
			current.method = "GET";
			current.body.clear();
			current.chunked = false;
			current.headers.Remove("Content-Length");
			current.headers.Remove("Content-Type");
			current.headers.Remove("Transfer-Encoding");
		}
		else if ((status == 301 || status == 302) && StringEqualsIgnoreCase(current.method, "POST")) {
			current.method = "GET";
			current.body.clear();
			current.chunked = false;
			current.headers.Remove("Content-Length");
			current.headers.Remove("Content-Type");
			current.headers.Remove("Transfer-Encoding");
		}

		current.url = nextUrl;
		current.headers.Remove("Host");  // 由新 URL 重新生成
		if (crossHost) {
			current.headers.Remove("Authorization");
			current.headers.Remove("Cookie");
		}
	}
}

bool HttpConnection::Request(const std::string& method, const std::string& url,
	const HttpHeaders& headers, const std::string& body,
	HttpResponse& response, int timeoutMs) {
	HttpRequest request;
	request.method    = method;
	request.url       = url;
	request.headers   = headers;
	request.body      = body;
	request.timeoutMs = timeoutMs;
	return Execute(request, response);
}

bool HttpConnection::Get(const std::string& url, HttpResponse& response, int timeoutMs) {
	return Request("GET", url, defaultHeaders_, std::string(), response, timeoutMs);
}

bool HttpConnection::Head(const std::string& url, HttpResponse& response, int timeoutMs) {
	return Request("HEAD", url, defaultHeaders_, std::string(), response, timeoutMs);
}

bool HttpConnection::Post(const std::string& url, const std::string& body,
	HttpResponse& response, int timeoutMs) {
	return Request("POST", url, defaultHeaders_, body, response, timeoutMs);
}

bool HttpConnection::Post(const std::string& url, const std::string& body,
	const std::string& contentType, HttpResponse& response, int timeoutMs) {
	HttpHeaders headers = defaultHeaders_;
	if (!contentType.empty()) headers.Set("Content-Type", contentType);
	return Request("POST", url, headers, body, response, timeoutMs);
}

bool HttpConnection::Put(const std::string& url, const std::string& body,
	const std::string& contentType, HttpResponse& response, int timeoutMs) {
	HttpHeaders headers = defaultHeaders_;
	if (!contentType.empty()) headers.Set("Content-Type", contentType);
	return Request("PUT", url, headers, body, response, timeoutMs);
}

bool HttpConnection::Patch(const std::string& url, const std::string& body,
	const std::string& contentType, HttpResponse& response, int timeoutMs) {
	HttpHeaders headers = defaultHeaders_;
	if (!contentType.empty()) headers.Set("Content-Type", contentType);
	return Request("PATCH", url, headers, body, response, timeoutMs);
}

bool HttpConnection::Delete(const std::string& url, HttpResponse& response, int timeoutMs) {
	return Request("DELETE", url, defaultHeaders_, std::string(), response, timeoutMs);
}

bool HttpConnection::Options(const std::string& url, HttpResponse& response, int timeoutMs) {
	return Request("OPTIONS", url, defaultHeaders_, std::string(), response, timeoutMs);
}

bool HttpConnection::Trace(const std::string& url, HttpResponse& response, int timeoutMs) {
	return Request("TRACE", url, defaultHeaders_, std::string(), response, timeoutMs);
}

bool HttpConnection::LoadRequest(const std::string& raw, HttpRequest& request, std::string* error) {
	return request.Load(raw, error);
}

bool HttpConnection::LoadRequest(const std::wstring& raw, HttpRequest& request, std::string* error) {
	return request.Load(raw, error);
}

bool HttpConnection::LoadResponse(const std::string& raw, HttpResponse& response, std::string* error,
	bool noBody) {
	return response.Load(raw, error, noBody);
}

bool HttpConnection::LoadResponse(const std::wstring& raw, HttpResponse& response, std::string* error,
	bool noBody) {
	return response.Load(raw, error, noBody);
}

std::string HttpConnection::ExportRequest(const HttpRequest& request) {
	return request.ToString();
}

std::wstring HttpConnection::ExportRequestW(const HttpRequest& request) {
	return request.ToWString();
}

std::string HttpConnection::ExportResponse(const HttpResponse& response) {
	return response.ToString();
}

std::wstring HttpConnection::ExportResponseW(const HttpResponse& response) {
	return response.ToWString();
}

// ============================ HTTP 服务端 ============================
namespace {

constexpr size_t kServerReadChunk = 64 * 1024;

std::string StatusReason(int status) {
	switch (status) {
	case 100: return "Continue";
	case 101: return "Switching Protocols";
	case 200: return "OK";
	case 201: return "Created";
	case 202: return "Accepted";
	case 204: return "No Content";
	case 206: return "Partial Content";
	case 301: return "Moved Permanently";
	case 302: return "Found";
	case 303: return "See Other";
	case 304: return "Not Modified";
	case 307: return "Temporary Redirect";
	case 308: return "Permanent Redirect";
	case 400: return "Bad Request";
	case 401: return "Unauthorized";
	case 403: return "Forbidden";
	case 404: return "Not Found";
	case 405: return "Method Not Allowed";
	case 408: return "Request Timeout";
	case 411: return "Length Required";
	case 413: return "Payload Too Large";
	case 414: return "URI Too Long";
	case 431: return "Request Header Fields Too Large";
	case 500: return "Internal Server Error";
	case 501: return "Not Implemented";
	case 503: return "Service Unavailable";
	default: return "OK";
	}
}

bool HeaderHasToken(const HttpHeaders& headers, const char* name,
	const std::string& token) {
	for (const std::string& value : headers.GetAll(name)) {
		for (const std::string& item : StringTokenize(value, ",")) {
			if (StringEqualsIgnoreCase(StringTrimCopy(item), token)) return true;
		}
	}
	return false;
}

bool TryDecodeChunked(const std::string& input, std::string& body,
	size_t& consumed, bool& needMore, size_t maxBodyBytes,
	std::string& error) {
	body.clear();
	consumed = 0;
	needMore = false;
	size_t pos = 0;
	for (;;) {
		const size_t lineEnd = input.find("\r\n", pos);
		if (lineEnd == std::string::npos) {
			needMore = true;
			return true;
		}
		std::string line = input.substr(pos, lineEnd - pos);
		pos = lineEnd + 2;
		const size_t semicolon = line.find(';');
		if (semicolon != std::string::npos) line.resize(semicolon);
		line = StringTrimCopy(line);
		if (line.empty()) {
			error = "invalid chunk size";
			return false;
		}
		uint64_t chunkSize = 0;
		for (char c : line) {
			int digit = -1;
			if (c >= '0' && c <= '9') digit = c - '0';
			else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
			else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
			if (digit < 0 || chunkSize >
				((std::numeric_limits<uint64_t>::max)() -
				 static_cast<uint64_t>(digit)) / 16) {
				error = "invalid chunk size";
				return false;
			}
			chunkSize = chunkSize * 16 + static_cast<uint64_t>(digit);
		}
		if (chunkSize == 0) {
			for (;;) {
				const size_t trailerEnd = input.find("\r\n", pos);
				if (trailerEnd == std::string::npos) {
					needMore = true;
					return true;
				}
				const bool empty = trailerEnd == pos;
				pos = trailerEnd + 2;
				if (empty) break;
			}
			consumed = pos;
			return true;
		}
		if (chunkSize > maxBodyBytes ||
			body.size() > maxBodyBytes - static_cast<size_t>(chunkSize)) {
			error = "request body too large";
			return false;
		}
		if (input.size() - pos < static_cast<size_t>(chunkSize) + 2) {
			needMore = true;
			return true;
		}
		body.append(input, pos, static_cast<size_t>(chunkSize));
		pos += static_cast<size_t>(chunkSize);
		if (input.compare(pos, 2, "\r\n") != 0) {
			error = "invalid chunk terminator";
			return false;
		}
		pos += 2;
	}
}

class HttpServerConnection final : public CustomConnection {
public:
	HttpServerConnection(SOCKET sock, const sockaddr_in& remote,
		HttpServer::Handler handler, TlsServerContext* tlsContext,
		bool secure, size_t maxHeaderBytes, size_t maxBodyBytes)
		: CustomConnection(sock, SocketConnectionRole::SERVER)
		, handler_(std::move(handler))
		, tlsContext_(tlsContext)
		, secure_(secure)
		, maxHeaderBytes_(maxHeaderBytes)
		, maxBodyBytes_(maxBodyBytes) {
		remoteAddress_ = InetNumberToString(ntohl(remote.sin_addr.s_addr));
		remoteAddress_ += ":";
		remoteAddress_ += std::to_string(ntohs(remote.sin_port));
	}

	void StartProtocol() {
		if (!secure_) {
			Process();
			return;
		}
		if (tlsContext_ == nullptr || !tlsContext_->IsValid()) {
			Fail("TLS server context is invalid");
			return;
		}
		tls_.reset(new TlsServerSession(*tlsContext_));
		TlsIoResult result;
		if (!tls_->Start(result)) {
			Fail(result.error.empty() ? "TLS handshake failed" : result.error);
			return;
		}
		if (!SendCiphertext(result.outbound)) return;
		if (result.handshakeDone) Process();
	}

	void OnSendDone() {
		if (pendingSends_ > 0) --pendingSends_;
		if (closeAfterSend_ && pendingSends_ == 0 && !stopped_) {
			stopped_ = true;
			Stop();
		}
	}

protected:
	std::unique_ptr<SocketSendContext> EncodeMessage(const BYTE* data,
		size_t size) override {
		return MakeSendContext(data, size);
	}

	bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override {
		if (stopped_ || closeAfterSend_ || !ctx || !ctx->buffer || bytes == 0) return true;
		if (secure_) {
			if (!tls_) {
				Fail("TLS server session is not started");
				return true;
			}
			TlsIoResult result;
			if (!tls_->Feed(ctx->buffer, bytes, result)) {
				Fail(result.error.empty() ? "TLS read failed" : result.error);
				return true;
			}
			if (!SendCiphertext(result.outbound)) return true;
			if (!result.plaintext.empty()) {
				buffer_.append(result.plaintext);
				Process();
			}
			if (result.closed) Fail("TLS connection closed");
		} else {
			buffer_.append(reinterpret_cast<const char*>(ctx->buffer), bytes);
			Process();
		}
		return true;
	}

private:
	void Fail(const std::string& error) {
		if (stopped_) return;
		stopped_ = true;
		lastError_ = error;
		Stop();
	}

	bool SendCiphertext(const std::string& data) {
		size_t offset = 0;
		while (offset < data.size()) {
			const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
			++pendingSends_;
			if (!Send(reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
				--pendingSends_;
				Fail("send failed");
				return false;
			}
			offset += chunk;
		}
		return true;
	}

	bool SendBytes(const std::string& data) {
		if (data.empty()) return true;
		if (!secure_) {
			size_t offset = 0;
			while (offset < data.size()) {
				const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
				++pendingSends_;
				if (!Send(reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
					--pendingSends_;
					Fail("send failed");
					return false;
				}
				offset += chunk;
			}
			return true;
		}
		if (!tls_) {
			Fail("TLS server session is not started");
			return false;
		}
		TlsIoResult result;
		if (!tls_->Write(data.data(), data.size(), result)) {
			Fail(result.error.empty() ? "TLS write failed" : result.error);
			return false;
		}
		if (!SendCiphertext(result.outbound)) return false;
		if (result.consumed < data.size()) {
			pendingTls_.append(data.data() + result.consumed,
				data.size() - result.consumed);
		}
		if (result.closed) {
			Fail("TLS connection closed");
			return false;
		}
		return FlushPending();
	}

	bool FlushPending() {
		while (!pendingTls_.empty()) {
			if (!tls_) return false;
			TlsIoResult result;
			if (!tls_->Write(pendingTls_.data(), pendingTls_.size(), result)) {
				Fail(result.error.empty() ? "TLS write failed" : result.error);
				return false;
			}
			if (!SendCiphertext(result.outbound)) return false;
			if (result.consumed == 0) break;
			pendingTls_.erase(0, result.consumed);
			if (result.closed) {
				Fail("TLS connection closed");
				return false;
			}
		}
		return true;
	}

	void Process() {
		if (stopped_) return;
		for (;;) {
			if (buffer_.size() > maxHeaderBytes_ + maxBodyBytes_ + 8192) {
				SendSimple(431, "request too large", false);
				return;
			}
			const size_t headerEnd = buffer_.find("\r\n\r\n");
			if (headerEnd == std::string::npos) {
				if (buffer_.size() > maxHeaderBytes_) {
					SendSimple(431, "request header too large", false);
				}
				return;
			}
			if (headerEnd > maxHeaderBytes_) {
				SendSimple(431, "request header too large", false);
				return;
			}

			const std::string head = buffer_.substr(0, headerEnd);
			const size_t lineEnd = head.find("\r\n");
			if (lineEnd == std::string::npos) {
				SendSimple(400, "bad request", false);
				return;
			}
			const std::string requestLine = head.substr(0, lineEnd);
			const size_t firstSpace = requestLine.find(' ');
			const size_t secondSpace = firstSpace == std::string::npos
				? std::string::npos : requestLine.find(' ', firstSpace + 1);
			if (firstSpace == std::string::npos || secondSpace == std::string::npos) {
				SendSimple(400, "bad request line", false);
				return;
			}
			HttpServerRequest request;
			request.method = requestLine.substr(0, firstSpace);
			request.target = requestLine.substr(firstSpace + 1,
				secondSpace - firstSpace - 1);
			request.version = requestLine.substr(secondSpace + 1);
			request.remoteAddress = remoteAddress_;
			if (!IsValidToken(request.method) || request.target.empty() ||
				!StringStartsWithNoCase(request.version, "HTTP/")) {
				SendSimple(400, "bad request line", false);
				return;
			}
			if (!request.headers.Load(head.substr(lineEnd + 2))) {
				SendSimple(400, "bad request headers", false);
				return;
			}
			request.keepAlive = StringStartsWithNoCase(request.version, "HTTP/1.1")
				? !HeaderHasToken(request.headers, "Connection", "close")
				: HeaderHasToken(request.headers, "Connection", "keep-alive");

			const std::string transferEncoding = request.headers.Get("Transfer-Encoding");
			const std::string contentLength = request.headers.Get("Content-Length");
			bool chunked = false;
			if (!transferEncoding.empty()) {
				if (!StringEqualsIgnoreCase(StringTrimCopy(transferEncoding), "chunked")) {
					SendSimple(501, "unsupported transfer-encoding", false);
					return;
				}
				if (!contentLength.empty()) {
					SendSimple(400, "content-length with chunked", false);
					return;
				}
				chunked = true;
			}

			const size_t bodyStart = headerEnd + 4;
			size_t total = bodyStart;
			if (chunked) {
				std::string error;
				size_t consumed = 0;
				bool needMore = false;
				if (!TryDecodeChunked(buffer_.substr(bodyStart), request.body,
					consumed, needMore, maxBodyBytes_, error)) {
					SendSimple(400, error, false);
					return;
				}
				if (needMore) {
					if (!expectSent_ &&
						StringEqualsIgnoreCase(StringTrimCopy(request.headers.Get("Expect")), "100-continue")) {
						expectSent_ = true;
						SendBytes("HTTP/1.1 100 Continue\r\n\r\n");
					}
					return;
				}
				total = bodyStart + consumed;
			} else if (!contentLength.empty()) {
				uint64_t length = 0;
				if (!StringToUInt64(StringTrimCopy(contentLength), length) ||
					length > maxBodyBytes_) {
					SendSimple(413, "request body too large", false);
					return;
				}
				if (buffer_.size() - bodyStart < static_cast<size_t>(length)) {
					if (!expectSent_ &&
						StringEqualsIgnoreCase(StringTrimCopy(request.headers.Get("Expect")), "100-continue")) {
						expectSent_ = true;
						SendBytes("HTTP/1.1 100 Continue\r\n\r\n");
					}
					return;
				}
				request.body.assign(buffer_, bodyStart, static_cast<size_t>(length));
				total = bodyStart + static_cast<size_t>(length);
			}

			expectSent_ = false;
			buffer_.erase(0, total);

			HttpServerResponse response;
			bool handled = false;
			if (handler_) {
				try {
					handled = handler_(request, response);
				} catch (const std::exception& e) {
					response = HttpServerResponse{};
					response.statusCode = 500;
					response.reason = e.what();
					handled = false;
				} catch (...) {
					response = HttpServerResponse{};
					response.statusCode = 500;
					response.reason = "unhandled exception";
					handled = false;
				}
			}
			if (!handled && response.statusCode == 200) {
				response.statusCode = handler_ ? 500 : 404;
			}
			if (response.statusCode < 100 || response.statusCode > 599)
				response.statusCode = 500;

			if (!SendResponse(request, response, request.keepAlive)) return;
			if (!request.keepAlive) {
				closeAfterSend_ = true;
				if (pendingSends_ == 0) {
					stopped_ = true;
					Stop();
				}
				return;
			}
		}
	}

	void SendSimple(int status, const std::string& reason, bool keepAlive) {
		HttpServerRequest request;
		request.method = "GET";
		HttpServerResponse response;
		response.statusCode = status;
		response.reason = reason;
		response.body = reason;
		response.headers.Set("Content-Type", "text/plain");
		SendResponse(request, response, keepAlive);
		if (!keepAlive) {
			closeAfterSend_ = true;
			if (pendingSends_ == 0) {
				stopped_ = true;
				Stop();
			}
		}
	}

	bool SendResponse(const HttpServerRequest& request,
		const HttpServerResponse& response, bool keepAlive) {
		HttpHeaders headers = response.headers;
		headers.Remove("Content-Length");
		headers.Remove("Transfer-Encoding");
		if (!headers.Has("Server"))
			headers.Set("Server", "nbase-http/1.0");
		headers.Set("Connection", keepAlive ? "keep-alive" : "close");

		const bool noBody = StringEqualsIgnoreCase(request.method, "HEAD") ||
			response.statusCode == 204 || response.statusCode == 304;
		if (!noBody) {
			headers.Set("Content-Length", std::to_string(response.body.size()));
		} else if (StringEqualsIgnoreCase(request.method, "HEAD")) {
			headers.Set("Content-Length", std::to_string(response.body.size()));
		}

		const std::string reason = response.reason.empty()
			? StatusReason(response.statusCode) : response.reason;
		std::string wire = "HTTP/1.1 " + std::to_string(response.statusCode) +
			" " + reason + "\r\n";
		wire += headers.ToString();
		wire += "\r\n";
		if (!noBody) wire += response.body;
		return SendBytes(wire);
	}

	HttpServer::Handler handler_;
	TlsServerContext* tlsContext_ = nullptr;
	bool secure_ = false;
	size_t maxHeaderBytes_ = 64 * 1024;
	size_t maxBodyBytes_ = 32 * 1024 * 1024;
	std::unique_ptr<TlsServerSession> tls_;
	std::string pendingTls_;
	std::string buffer_;
	std::string remoteAddress_;
	std::string lastError_;
	bool stopped_ = false;
	bool expectSent_ = false;
	bool closeAfterSend_ = false;
	int  pendingSends_ = 0;
};

}  // namespace

class HttpServer::Impl final : public CustomServer {
public:
	Impl() {
		AttachEvent([this](CustomSocket* object, SocketEventType type) {
			if (type == SocketEventType::CONNECTED) {
				auto* connection = static_cast<HttpServerConnection*>(object);
				if (connection) connection->StartProtocol();
			} else if (type == SocketEventType::SEND_DONE) {
				auto* connection = static_cast<HttpServerConnection*>(object);
				if (connection) connection->OnSendDone();
			}
			return true;
		});
	}

	~Impl() override {
		Stop();
	}

	void SetHandler(Handler handler) {
		if (!GetRunningStatus()) handler_ = std::move(handler);
	}

	bool Start(const HttpServerOptions& options) {
		if (GetRunningStatus()) {
			lastError_ = "HTTP server is already running";
			return false;
		}
		options_ = options;
		if (options_.maxHeaderBytes == 0) options_.maxHeaderBytes = 64 * 1024;
		if (options_.maxBodyBytes == 0) options_.maxBodyBytes = 32 * 1024 * 1024;
		if (options_.tls) {
			TlsServerOptions tlsOptions;
			tlsOptions.certFile = options_.certFile;
			tlsOptions.keyFile = options_.keyFile;
			tlsOptions.caFile = options_.caFile;
			tlsOptions.caPath = options_.caPath;
			tlsOptions.requireClientCert = options_.requireClientCert;
			tlsContext_.reset(new TlsServerContext(tlsOptions));
			if (!tlsContext_->IsValid()) {
				lastError_ = tlsContext_->Error();
				tlsContext_.reset();
				return false;
			}
		} else {
			tlsContext_.reset();
		}
		if (!Bind(options_.bindAddress, options_.port)) {
			lastError_ = "HTTP server bind failed";
			return false;
		}
		if (!CustomServer::Start()) {
			lastError_ = "HTTP server start failed";
			return false;
		}
		return true;
	}

	void Stop() {
		CustomServer::Stop();
		tlsContext_.reset();
	}

	bool IsRunning() const { return GetRunningStatus(); }
	uint16_t GetPort() const { return GetLocalPort(); }
	std::string LastError() const { return lastError_; }

protected:
	std::unique_ptr<CustomConnection> OnAccept(SOCKET clientSock,
		const sockaddr_in& remoteAddr) override {
		auto connection = std::make_unique<HttpServerConnection>(
			clientSock, remoteAddr, handler_, tlsContext_.get(),
			options_.tls, options_.maxHeaderBytes, options_.maxBodyBytes);
		HttpServerConnection* raw = connection.get();
		connection->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
			return NotifyFrom(raw, type);
		});
		return connection;
	}

private:
	Handler handler_;
	HttpServerOptions options_;
	std::unique_ptr<TlsServerContext> tlsContext_;
	std::string lastError_;
};

HttpServer::HttpServer() : impl_(new Impl()) {}
HttpServer::~HttpServer() = default;

void HttpServer::SetHandler(Handler handler) {
	impl_->SetHandler(std::move(handler));
}

bool HttpServer::Start(const HttpServerOptions& options) {
	return impl_->Start(options);
}

void HttpServer::Stop() {
	impl_->Stop();
}

bool HttpServer::IsRunning() const {
	return impl_->IsRunning();
}

uint16_t HttpServer::GetPort() const {
	return impl_->GetPort();
}

std::string HttpServer::LastError() const {
	return impl_->LastError();
}

}  // namespace nbase
