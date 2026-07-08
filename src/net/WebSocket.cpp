#include "net/WebSocket.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <sstream>

namespace trading::net {

namespace {

constexpr const char* kWebSocketGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

std::string trim(std::string value) {
    auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::uint32_t leftRotate(std::uint32_t value, std::uint32_t bits) {
    return (value << bits) | (value >> (32U - bits));
}

std::array<std::uint8_t, 20> sha1(const std::string& input) {
    std::vector<std::uint8_t> data(input.begin(), input.end());
    const std::uint64_t bit_len = static_cast<std::uint64_t>(data.size()) * 8U;
    data.push_back(0x80);
    while ((data.size() % 64) != 56) {
        data.push_back(0);
    }
    for (int i = 7; i >= 0; --i) {
        data.push_back(static_cast<std::uint8_t>((bit_len >> (i * 8)) & 0xFFU));
    }

    std::uint32_t h0 = 0x67452301;
    std::uint32_t h1 = 0xEFCDAB89;
    std::uint32_t h2 = 0x98BADCFE;
    std::uint32_t h3 = 0x10325476;
    std::uint32_t h4 = 0xC3D2E1F0;

    for (std::size_t chunk = 0; chunk < data.size(); chunk += 64) {
        std::uint32_t w[80]{};
        for (int i = 0; i < 16; ++i) {
            const std::size_t offset = chunk + static_cast<std::size_t>(i) * 4;
            w[i] = (static_cast<std::uint32_t>(data[offset]) << 24) |
                   (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
                   (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
                   static_cast<std::uint32_t>(data[offset + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = leftRotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        std::uint32_t a = h0;
        std::uint32_t b = h1;
        std::uint32_t c = h2;
        std::uint32_t d = h3;
        std::uint32_t e = h4;

        for (int i = 0; i < 80; ++i) {
            std::uint32_t f = 0;
            std::uint32_t k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            const std::uint32_t temp = leftRotate(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = leftRotate(b, 30);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<std::uint8_t, 20> digest{};
    const std::array<std::uint32_t, 5> words{h0, h1, h2, h3, h4};
    for (std::size_t i = 0; i < words.size(); ++i) {
        digest[i * 4] = static_cast<std::uint8_t>((words[i] >> 24) & 0xFFU);
        digest[i * 4 + 1] = static_cast<std::uint8_t>((words[i] >> 16) & 0xFFU);
        digest[i * 4 + 2] = static_cast<std::uint8_t>((words[i] >> 8) & 0xFFU);
        digest[i * 4 + 3] = static_cast<std::uint8_t>(words[i] & 0xFFU);
    }
    return digest;
}

std::string base64Encode(const std::uint8_t* data, std::size_t len) {
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (std::size_t i = 0; i < len; i += 3) {
        const std::uint32_t a = data[i];
        const std::uint32_t b = i + 1 < len ? data[i + 1] : 0;
        const std::uint32_t c = i + 2 < len ? data[i + 2] : 0;
        const std::uint32_t triple = (a << 16) | (b << 8) | c;
        out.push_back(alphabet[(triple >> 18) & 0x3F]);
        out.push_back(alphabet[(triple >> 12) & 0x3F]);
        out.push_back(i + 1 < len ? alphabet[(triple >> 6) & 0x3F] : '=');
        out.push_back(i + 2 < len ? alphabet[triple & 0x3F] : '=');
    }
    return out;
}

void appendLength(std::vector<std::uint8_t>& frame, std::size_t length) {
    if (length <= 125) {
        frame.push_back(static_cast<std::uint8_t>(length));
    } else if (length <= 65535) {
        frame.push_back(126);
        frame.push_back(static_cast<std::uint8_t>((length >> 8) & 0xFFU));
        frame.push_back(static_cast<std::uint8_t>(length & 0xFFU));
    } else {
        frame.push_back(127);
        for (int i = 7; i >= 0; --i) {
            frame.push_back(static_cast<std::uint8_t>((length >> (i * 8)) & 0xFFU));
        }
    }
}

} // namespace

bool WebSocketCodec::isUpgradeRequest(const std::string& request) {
    const std::string normalized = lower(request);
    return normalized.find("upgrade: websocket") != std::string::npos &&
           normalized.find("sec-websocket-key:") != std::string::npos;
}

std::optional<std::string> WebSocketCodec::extractKey(const std::string& request) {
    std::istringstream input(request);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        if (lower(trim(line.substr(0, colon))) == "sec-websocket-key") {
            return trim(line.substr(colon + 1));
        }
    }
    return std::nullopt;
}

std::string WebSocketCodec::acceptKey(const std::string& client_key) {
    const std::array<std::uint8_t, 20> digest = sha1(client_key + kWebSocketGuid);
    return base64Encode(digest.data(), digest.size());
}

std::string WebSocketCodec::handshakeResponse(const std::string& client_key) {
    return "HTTP/1.1 101 Switching Protocols\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Accept: " + acceptKey(client_key) + "\r\n\r\n";
}

std::vector<std::uint8_t> WebSocketCodec::encodeTextFrame(const std::string& payload) {
    std::vector<std::uint8_t> frame;
    frame.reserve(payload.size() + 10);
    frame.push_back(0x80U | static_cast<std::uint8_t>(WebSocketOpcode::Text));
    appendLength(frame, payload.size());
    frame.insert(frame.end(), payload.begin(), payload.end());
    return frame;
}

std::vector<std::uint8_t> WebSocketCodec::encodeCloseFrame() {
    return {0x80U | static_cast<std::uint8_t>(WebSocketOpcode::Close), 0};
}

std::vector<std::uint8_t> WebSocketCodec::encodePongFrame(const std::string& payload) {
    std::vector<std::uint8_t> frame;
    frame.push_back(0x80U | static_cast<std::uint8_t>(WebSocketOpcode::Pong));
    appendLength(frame, payload.size());
    frame.insert(frame.end(), payload.begin(), payload.end());
    return frame;
}

std::optional<WebSocketFrame> WebSocketCodec::decodeFrame(std::vector<std::uint8_t>& buffer) {
    if (buffer.size() < 2) {
        return std::nullopt;
    }

    const std::uint8_t first = buffer[0];
    const std::uint8_t second = buffer[1];
    const bool fin = (first & 0x80U) != 0;
    const auto opcode = static_cast<WebSocketOpcode>(first & 0x0FU);
    const bool masked = (second & 0x80U) != 0;
    std::uint64_t length = second & 0x7FU;
    std::size_t offset = 2;

    if (length == 126) {
        if (buffer.size() < 4) {
            return std::nullopt;
        }
        length = (static_cast<std::uint64_t>(buffer[2]) << 8) | buffer[3];
        offset = 4;
    } else if (length == 127) {
        if (buffer.size() < 10) {
            return std::nullopt;
        }
        length = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            length = (length << 8) | buffer[2 + i];
        }
        offset = 10;
        if (length > 1024 * 1024) {
            buffer.clear();
            return WebSocketFrame{WebSocketOpcode::Close, "", true};
        }
    }

    std::array<std::uint8_t, 4> mask{};
    if (masked) {
        if (buffer.size() < offset + 4) {
            return std::nullopt;
        }
        std::memcpy(mask.data(), buffer.data() + offset, 4);
        offset += 4;
    }

    if (buffer.size() < offset + length) {
        return std::nullopt;
    }

    std::string payload;
    payload.resize(static_cast<std::size_t>(length));
    for (std::size_t i = 0; i < static_cast<std::size_t>(length); ++i) {
        std::uint8_t byte = buffer[offset + i];
        if (masked) {
            byte ^= mask[i % 4];
        }
        payload[i] = static_cast<char>(byte);
    }

    buffer.erase(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(offset + length));
    return WebSocketFrame{opcode, payload, fin};
}

} // namespace trading::net
