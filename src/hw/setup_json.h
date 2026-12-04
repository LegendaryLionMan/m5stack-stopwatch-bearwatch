#pragma once

#include <ArduinoJson.h>
#include <cstring>
#include <string_view>

namespace bear::device {
namespace setup_detail {
class RequestReader {
public:
    explicit RequestReader(std::string_view body) : remaining_(body) {}

    int read() {
        if (remaining_.empty()) return -1;
        const auto next = static_cast<unsigned char>(remaining_.front());
        remaining_.remove_prefix(1);
        return next;
    }

    size_t readBytes(char* buffer, size_t length) {
        if (length > remaining_.size()) length = remaining_.size();
        if (length == 0) return 0;
        std::memcpy(buffer, remaining_.data(), length);
        remaining_.remove_prefix(length);
        return length;
    }

    bool onlyTrailingWhitespace() const {
        return remaining_.find_first_not_of(" \t\r\n") == std::string_view::npos;
    }

private:
    std::string_view remaining_;
};
}  // namespace setup_detail

inline bool readSetupRequest(JsonDocument& request, std::string_view body) {
    setup_detail::RequestReader reader(body);
    const auto error = deserializeJson(request, reader, DeserializationOption::NestingLimit(8));
    return !error && request.is<JsonObject>() && reader.onlyTrailingWhitespace();
}
}  // namespace bear::device
