#pragma once

#include <ArduinoJson.h>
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
        if (inString_) {
            if (next < ' ') valid_ = false;
            if (escaped_) escaped_ = false;
            else if (next == '\\') escaped_ = true;
            else if (next == '"') inString_ = false;
        } else if (next == '"') {
            inString_ = true;
        }
        return next;
    }

    size_t readBytes(char* buffer, size_t length) {
        if (length > remaining_.size()) length = remaining_.size();
        for (size_t i = 0; i < length; ++i) buffer[i] = static_cast<char>(read());
        return length;
    }

    bool onlyTrailingWhitespace() const {
        return valid_ && remaining_.find_first_not_of(" \t\r\n") == std::string_view::npos;
    }

private:
    std::string_view remaining_;
    bool inString_ = false;
    bool escaped_ = false;
    bool valid_ = true;
};
}  // namespace setup_detail

inline bool readSetupRequest(JsonDocument& request, std::string_view body) {
    setup_detail::RequestReader reader(body);
    const auto error = deserializeJson(request, reader, DeserializationOption::NestingLimit(8));
    return !error && request.is<JsonObject>() && reader.onlyTrailingWhitespace();
}
}  // namespace bear::device
