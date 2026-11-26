# http_util minimal example

Files:

- `http_example.cpp` - client code using `nbase::HttpConnection::Get`.
- `local_http_server.h` - a one-request local test server, so the example runs
  without any external service.
- `build_and_run.cmd` - x64 MSVC build + run script.

## Run

```bat
build_and_run.cmd
```

Expected output (port varies):

```text
GET http://127.0.0.1:63723/hello
ok=1 status=200
body=hello from http_util example
```

## Optional URL

```bat
http_example.exe https://example.com/
```

With an argument the local server is skipped and the URL is requested directly.
For a private CA or explicit CA bundle, use `nbase::HttpRequest` and set
`caFile` / `caPath`; `HttpConnection::Get` uses the default system/OpenSSL trust
configuration.
