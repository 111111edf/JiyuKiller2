#ifndef BASE_NETWORK_HTTP_UTIL_H_
#define BASE_NETWORK_HTTP_UTIL_H_

#include "base/base_export.h"
#include "base/network/nio_base.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nbase {

// ============================ HTTP 协议头 ============================
// 大小写不敏感地按名称查找/替换；保留插入顺序；支持重复字段（如 Set-Cookie）。
class BASE_EXPORT HttpHeaders {
public:
    enum class Preset {
        Empty,        // 不添加任何默认字段
        Request,      // User-Agent / Accept / Accept-Encoding / Connection: close
        JsonRequest,  // Request + Content-Type: application/json
        FormRequest,  // Request + Content-Type: application/x-www-form-urlencoded
        Response      // Connection: close
    };

    /// 默认使用 Request 预设。
    HttpHeaders();
    explicit HttpHeaders(Preset preset);

    /// 清空后重新应用预设。
    void Clear();
    void ApplyPreset(Preset preset);

    /// 从 "Name: value" 头块载入（支持 CRLF/LF、续行、直到空行为止）。
    /// 成功后替换当前内容；解析失败返回 false 且不修改当前内容。
    bool Load(const std::string& text);
    bool Load(const std::wstring& text);

    /// 导出为头块；每个字段以 CRLF（或 LF）结尾，不附加额外空行。
    std::string ToString(bool crlf = false) const;
    std::wstring ToWString(bool crlf = false) const;

    bool        Has(const std::string& name) const;
    std::string Get(const std::string& name) const;
    std::vector<std::string> GetAll(const std::string& name) const;

    /// 替换同名字段（移除重复项）；不存在则追加。
    /// 名称/值非法（空名称、CR/LF）时忽略。
    void Set(const std::string& name, const std::string& value);
    /// 追加字段，允许重名（例如多个 Set-Cookie）。
    void Add(const std::string& name, const std::string& value);
    /// 删除全部同名字段；返回是否删除过。
    bool Remove(const std::string& name);

    size_t Count() const { return headers_.size(); }
    const std::vector<std::pair<std::string, std::string>>& Items() const { return headers_; }

private:
    std::vector<std::pair<std::string, std::string>> headers_;
};

// 兼容单数命名。
using HttpHeader = HttpHeaders;

struct BASE_EXPORT HttpUrl {
    std::string scheme;      // "http" 或 "https"
    std::string host;        // 主机名或点分 IP
    uint16_t    port = 80;
    std::string target;      // path[?query]，至少为 "/"
    std::string hostHeader;  // host 或 host:port（默认端口省略）
};

struct BASE_EXPORT ProxyOptions {
    ProxyType   type = kProxyTypeNone;
    std::string host;
    uint16_t    port = 0;
    std::string username;
    std::string password;

    bool IsSet() const {
        return type != kProxyTypeNone && !host.empty() && port != 0;
    }
};

struct BASE_EXPORT HttpRequest {
    std::string method = "GET";
    std::string url;
    HttpHeaders headers;  // 默认 Request 预设
    std::string body;
    int         timeoutMs = 10000;
    bool        followRedirects = true;
    int         maxRedirects = 5;
    bool        chunked = false;         // 使用 Transfer-Encoding: chunked 发送 body
    bool        autoDecompress = true;   // 自动解压 gzip/deflate 响应
    ProxyOptions proxy;

    // HTTPS 选项；HTTP URL 忽略。
    bool        verifyPeer = true;
    std::string caFile;  // PEM CA 文件；为空时使用 OpenSSL 默认证书路径
    std::string caPath;  // CA 目录

    /// 序列化为线上请求（自动补 Host/Content-Length/默认头）。
    /// URL 无法解析时返回空字符串。
    std::string  ToString() const;
    std::wstring ToWString() const;

    /// 从完整 HTTP 请求文本载入（需要 Host 头或绝对 URL）。
    bool Load(const std::string& raw, std::string* error = nullptr);
    bool Load(const std::wstring& raw, std::string* error = nullptr);
};

struct BASE_EXPORT HttpResponse {
    int         statusCode = 0;
    std::string reason;
    HttpHeaders headers{ HttpHeaders::Preset::Empty };
    std::string body;
    std::string error;  // 传输/解析失败原因；成功收到响应时为空

    bool ok() const { return statusCode >= 200 && statusCode < 300; }
    std::string              GetHeader(const std::string& name) const;
    std::vector<std::string> GetHeaders(const std::string& name) const;

    /// 从完整 HTTP 响应文本载入（支持 Content-Length、chunked、close 定界）。
    /// noBody 用于载入 HEAD 响应：有 Content-Length 但没有正文。
    bool Load(const std::string& raw, std::string* error = nullptr, bool noBody = false);
    bool Load(const std::wstring& raw, std::string* error = nullptr, bool noBody = false);

    std::string  ToString() const;
    std::wstring ToWString() const;
};

/// 解析 http URL；不进行 DNS 解析。失败返回 false。
BASE_EXPORT bool ParseHttpUrl(const std::string& url, HttpUrl& out);

// ============================ HTTP 连接 ============================
// 每次 Execute 使用一条独立的 TCP/TLS 连接完成“连接→发送→接收→关闭”，
// 支持 http:// 与 https://，以及 GET/HEAD/POST/PUT/DELETE/PATCH/OPTIONS/TRACE
// 及自定义方法。支持 HTTP/HTTPS 代理（HTTP CONNECT）与 SOCKS5 代理；
// 不支持 HTTP/2、请求流式 chunked（整体 body 可分块发送）；
// 支持响应 chunked 与 gzip/deflate 自动解压。
// defaultHeaders 用于便捷方法，并在 Execute 时补齐请求中缺失的默认头。
// 服务端见 HttpServer，支持 HTTP/HTTPS、keep-alive、请求 chunked。
class BASE_EXPORT HttpConnection {
public:    HttpConnection();
    explicit HttpConnection(const HttpHeaders& defaultHeaders);
    ~HttpConnection();

    HttpConnection(const HttpConnection&) = delete;
    HttpConnection& operator=(const HttpConnection&) = delete;

    void SetDefaultHeaders(const HttpHeaders& headers);
    const HttpHeaders& GetDefaultHeaders() const { return defaultHeaders_; }
    void SetProxy(const ProxyOptions& proxy) { proxy_ = proxy; }
    const ProxyOptions& GetProxy() const { return proxy_; }

    /// 执行请求；request.followRedirects 控制 3xx 自动跟随。
    /// 返回 true 表示收到完整 HTTP 响应（即使状态码非 2xx）。
    bool Execute(const HttpRequest& request, HttpResponse& response);

    bool Request(const std::string& method, const std::string& url,
                 const HttpHeaders& headers, const std::string& body,
                 HttpResponse& response, int timeoutMs = 10000);

    bool Get(const std::string& url, HttpResponse& response, int timeoutMs = 10000);
    bool Head(const std::string& url, HttpResponse& response, int timeoutMs = 10000);
    bool Post(const std::string& url, const std::string& body,
              HttpResponse& response, int timeoutMs = 10000);
    bool Post(const std::string& url, const std::string& body, const std::string& contentType,
              HttpResponse& response, int timeoutMs = 10000);
    bool Put(const std::string& url, const std::string& body, const std::string& contentType,
             HttpResponse& response, int timeoutMs = 10000);
    bool Patch(const std::string& url, const std::string& body, const std::string& contentType,
               HttpResponse& response, int timeoutMs = 10000);
    bool Delete(const std::string& url, HttpResponse& response, int timeoutMs = 10000);
    bool Options(const std::string& url, HttpResponse& response, int timeoutMs = 10000);
    bool Trace(const std::string& url, HttpResponse& response, int timeoutMs = 10000);

    /// 原始报文载入/导出（字符串与宽字符串）。
    static bool LoadRequest(const std::string& raw, HttpRequest& request, std::string* error = nullptr);
    static bool LoadRequest(const std::wstring& raw, HttpRequest& request, std::string* error = nullptr);
    static bool LoadResponse(const std::string& raw, HttpResponse& response, std::string* error = nullptr,
                             bool noBody = false);
    static bool LoadResponse(const std::wstring& raw, HttpResponse& response, std::string* error = nullptr,
                             bool noBody = false);
    static std::string  ExportRequest(const HttpRequest& request);
    static std::wstring ExportRequestW(const HttpRequest& request);
    static std::string  ExportResponse(const HttpResponse& response);
    static std::wstring ExportResponseW(const HttpResponse& response);

private:
    HttpHeaders defaultHeaders_;
    ProxyOptions proxy_;
};

// ============================ HTTP 服务端 ============================
// 支持 HTTP/HTTPS、keep-alive、流水线请求、Content-Length / chunked 请求体。
// Handler 在服务器 IOCP 线程执行；耗时任务应转交工作线程，不要阻塞该回调。
struct BASE_EXPORT HttpServerRequest {
    std::string method;
    std::string target;
    std::string version;
    HttpHeaders headers{ HttpHeaders::Preset::Empty };
    std::string body;
    std::string remoteAddress;
    bool        keepAlive = false;
};

struct BASE_EXPORT HttpServerResponse {
    int         statusCode = 200;
    std::string reason;
    HttpHeaders headers{ HttpHeaders::Preset::Empty };
    std::string body;
};

struct BASE_EXPORT HttpServerOptions {
    std::string bindAddress = "0.0.0.0";
    uint16_t    port = 0;

    bool        tls = false;
    std::string certFile;
    std::string keyFile;
    std::string caFile;
    std::string caPath;
    bool        requireClientCert = false;

    size_t maxHeaderBytes = 64 * 1024;
    size_t maxBodyBytes = 32 * 1024 * 1024;
};

class BASE_EXPORT HttpServer {
public:
    using Handler = std::function<bool(const HttpServerRequest& request,
                                       HttpServerResponse& response)>;

    HttpServer();
    ~HttpServer();

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    // Set before Start().  The handler runs on the server's IOCP thread.
    void SetHandler(Handler handler);

    bool Start(const HttpServerOptions& options);
    void Stop();

    bool     IsRunning() const;
    uint16_t GetPort() const;
    std::string LastError() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nbase

#endif  // BASE_NETWORK_HTTP_UTIL_H_
