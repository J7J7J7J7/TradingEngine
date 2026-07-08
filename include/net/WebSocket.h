#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace trading::net {

enum class WebSocketOpcode : std::uint8_t {
    Continuation = 0x0,
    Text = 0x1,
    Close = 0x8,
    Ping = 0x9,
    Pong = 0xA
};

struct WebSocketFrame {
    WebSocketOpcode opcode{WebSocketOpcode::Text};
    std::string payload;
    bool fin{true};
};

class WebSocketCodec {
public:
    static bool isUpgradeRequest(const std::string& request);
    static std::optional<std::string> extractKey(const std::string& request);
    static std::string acceptKey(const std::string& client_key);
    static std::string handshakeResponse(const std::string& client_key);

    static std::vector<std::uint8_t> encodeTextFrame(const std::string& payload);
    static std::vector<std::uint8_t> encodeCloseFrame();
    static std::vector<std::uint8_t> encodePongFrame(const std::string& payload);

    // Returns std::nullopt when the buffer does not yet contain a full frame.
    static std::optional<WebSocketFrame> decodeFrame(std::vector<std::uint8_t>& buffer);
};

} // namespace trading::net
