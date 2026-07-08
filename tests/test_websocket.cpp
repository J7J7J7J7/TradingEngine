#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "net/WebSocket.h"

namespace {

std::vector<std::uint8_t> makeMaskedFrame(const std::string& payload) {
    std::vector<std::uint8_t> frame;
    frame.push_back(0x81);
    frame.push_back(static_cast<std::uint8_t>(0x80U | payload.size()));
    const std::uint8_t mask[4] = {1, 2, 3, 4};
    frame.insert(frame.end(), std::begin(mask), std::end(mask));
    for (std::size_t i = 0; i < payload.size(); ++i) {
        frame.push_back(static_cast<std::uint8_t>(payload[i]) ^ mask[i % 4]);
    }
    return frame;
}

} // namespace

int main() {
    const std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
    assert(trading::net::WebSocketCodec::acceptKey(key) == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");

    const std::string payload = "hello websocket";
    auto encoded = trading::net::WebSocketCodec::encodeTextFrame(payload);
    auto decoded = trading::net::WebSocketCodec::decodeFrame(encoded);
    assert(decoded.has_value());
    assert(decoded->opcode == trading::net::WebSocketOpcode::Text);
    assert(decoded->payload == payload);

    auto masked = makeMaskedFrame("masked text");
    auto decoded_masked = trading::net::WebSocketCodec::decodeFrame(masked);
    assert(decoded_masked.has_value());
    assert(decoded_masked->payload == "masked text");

    auto close_frame = trading::net::WebSocketCodec::encodeCloseFrame();
    auto decoded_close = trading::net::WebSocketCodec::decodeFrame(close_frame);
    assert(decoded_close.has_value());
    assert(decoded_close->opcode == trading::net::WebSocketOpcode::Close);

    std::cout << "test_websocket passed\n";
    return 0;
}
