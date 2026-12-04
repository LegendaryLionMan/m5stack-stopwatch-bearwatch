#include "hw/setup_json.h"

#include <cassert>
#include <cstdio>
#include <string>

int main() {
    using bear::device::readSetupRequest;
    JsonDocument request;
    const std::string body = R"({"id":9,"cmd":"set_config","config":{"watchlist":[{"symbol":"BTC/USD","venue":"AGG"}],"wifi":{"ssid":"Example {desk}"}}})";
    assert(readSetupRequest(request, "\t" + body + " \r\n"));
    assert(request["id"] == 9);
    assert(request["config"]["watchlist"][0]["symbol"] == "BTC/USD");
    assert(request["config"]["wifi"]["ssid"] == "Example {desk}");

    // The earlier parser accepted the first JSON document and ignored the suffix.
    assert(!deserializeJson(request, body + "diagnostic output"));
    assert(!readSetupRequest(request, body + "diagnostic output"));
    assert(!readSetupRequest(request, body + " {}"));
    assert(!readSetupRequest(request, body + std::string(1, '\0')));
    assert(!readSetupRequest(request, body.substr(0, body.size() - 1)));
    assert(!readSetupRequest(request, "[{}]"));
    assert(!readSetupRequest(request, R"({"deep":[[[[[[[[[]]]]]]]]]})"));
    assert(readSetupRequest(request, R"({"name":"haptic"})"));
    assert(request["name"] == "haptic");
    std::puts("Setup JSON framing passed.");
}
