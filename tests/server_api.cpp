// Drives the demo API the way the web page does, without sockets.
#include <iostream>

#include "api.hpp"

using treelogic::server::Api;
using treelogic::server::Request;

#define CHECK(x)                                                       \
    do {                                                               \
        if (!(x)) {                                                    \
            std::cerr << "failed: " #x " (line " << __LINE__ << ")\n"; \
            return 1;                                                  \
        }                                                              \
    } while (false)

static bool has(const std::string& body, const std::string& text) {
    return body.find(text) != std::string::npos;
}

int main() {
    Api api;
    auto call = [&](std::string method, std::string path, std::map<std::string, std::string> query = {},
                    std::string body = "") { return api.handle({method, path, query, body}); };

    // Data trees
    auto r = call("POST", "/api/data/insert", {}, "hi");
    CHECK(r.status == 200 && has(r.body, "\"bit_path\":\"01101000 01101001\"") && has(r.body, "\"item_count\":1"));
    CHECK(has(call("POST", "/api/data/insert", {}, "hi").body, "\"already_stored\":true"));
    call("POST", "/api/data/insert", {}, "");
    call("POST", "/api/data/insert", {}, std::string("\x00\xff", 2));
    r = call("POST", "/api/data/contains", {}, "hi");
    CHECK(has(r.body, "\"found\":true") && !has(r.body, "\"found\":false"));
    r = call("POST", "/api/data/contains", {}, "h");
    CHECK(has(r.body, "\"found\":false") && !has(r.body, "\"found\":true"));
    r = call("GET", "/api/data/items");
    CHECK(has(r.body, "\"item_count\":3") && has(r.body, "\"preview\":\"00 ff\"") && has(r.body, "\"preview\":\"hi\""));
    r = call("POST", "/api/data/benchmark", {{"count", "2000"}, {"length", "8"}});
    CHECK(r.status == 200 && has(r.body, "BART") && !has(r.body, "\"all_found\":false"));
    CHECK(call("POST", "/api/data/benchmark", {{"count", "x"}}).status == 400);
    CHECK(has(call("POST", "/api/data/reset").body, "\"item_count\":0"));

    // Images: 3x2, two colours
    CHECK(call("GET", "/api/image/pixel").status == 400);  // nothing loaded yet
    const std::string red("\xff\x00\x00", 3), blue("\x00\x00\xff", 3);  // explicit length: they contain zero bytes
    std::string rgb = red + red + blue + red + blue + blue;
    CHECK(call("POST", "/api/image", {{"width", "3"}, {"height", "3"}}, rgb).status == 400);  // wrong size
    r = call("POST", "/api/image", {{"width", "3"}, {"height", "2"}, {"tile", "2"}}, rgb);
    CHECK(r.status == 200 && has(r.body, "\"distinct_colors\":2") && !has(r.body, "\"lossless\":false"));
    r = call("GET", "/api/image/pixel", {{"x", "2"}, {"y", "0"}});
    CHECK(has(r.body, "\"pixeltree\":{\"color\":[0,0,255]") && has(r.body, "\"paqo\":{\"color\":[0,0,255]"));
    CHECK(call("GET", "/api/image/pixel", {{"x", "3"}}).status == 400);
    r = call("GET", "/api/image/find", {{"r", "255"}});
    CHECK(has(r.body, "\"count\":3") && has(r.body, "\"engines_agree\":true") && has(r.body, "[[0,0],[1,0],[0,1]]"));
    r = call("GET", "/api/image/find-mask", {{"r", "255"}});
    CHECK(r.body.size() == 1 && static_cast<unsigned char>(r.body[0]) == 0b001011);
    CHECK(call("GET", "/api/image/reconstruct", {{"engine", "paqo"}}).body == rgb);
    CHECK(call("GET", "/api/image/reconstruct").body == rgb);
    CHECK(has(call("GET", "/api/image/regions").body, "\"total\":"));
    CHECK(call("GET", "/api/nope").status == 404);

    std::cout << "server API tests passed\n";
    return 0;
}
