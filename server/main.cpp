// TreeLogic demo server.
// Usage: treelogic_server [port=8080] [web_dir] [host=127.0.0.1]
#include <string>

#include "http.hpp"

#ifndef TREELOGIC_WEB_DIR
#define TREELOGIC_WEB_DIR "web"
#endif

int main(int argc, char** argv) {
    auto port = static_cast<unsigned short>(argc > 1 ? std::stoi(argv[1]) : 8080);
    std::string web_dir = argc > 2 ? argv[2] : TREELOGIC_WEB_DIR;
    const char* host = argc > 3 ? argv[3] : "127.0.0.1";
    treelogic::server::Server server(web_dir);
    return server.run(host, port);
}
