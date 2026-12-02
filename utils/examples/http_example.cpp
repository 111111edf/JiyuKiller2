// Minimal http_util example.
//
// Build:  build_and_run.cmd
// Run:    http_example.exe [url]
//
// With no argument it starts a one-request local HTTP server, issues a GET
// through nbase::HttpConnection, prints the response, and exits.

#include "local_http_server.h"

#include "base/network/http_util.h"

#include <winsock2.h>

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
	WSADATA wsa = {};
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		std::printf("WSAStartup failed\n");
		return 1;
	}

	nbase::HttpConnection connection;
	nbase::HttpResponse response;
	std::string url;

	example::LocalHttpServer server;
	if (argc > 1) {
		url = argv[1];
	} else {
		std::string error;
		if (!server.Start(error)) {
			std::printf("start local server failed: %s\n", error.c_str());
			WSACleanup();
			return 1;
		}
		url = "http://127.0.0.1:" + std::to_string(server.port()) + "/hello";
		url = "https://www.bilibili.com/video/BV1btH36uEru";
	}

	std::printf("GET %s\n", url.c_str());
	const bool ok = connection.Get(url, response);
	const char* c = response.body.c_str();
	server.Stop();

	std::printf("ok=%d status=%d\n",
				ok ? 1 : 0, response.statusCode);
	std::printf("body=%s\n", response.body.c_str());
	if (!ok || response.statusCode != 200) {
		std::printf("error=%s\n", response.error.c_str());
	}

	WSACleanup();
	return ok && response.statusCode == 200 ? 0 : 1;
}
