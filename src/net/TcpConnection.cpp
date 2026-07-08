#include "net/TcpConnection.h"

#include <unistd.h>

#include "net/WebSocket.h"

namespace trading::net {

TcpConnection::~TcpConnection() {
    close();
}

void TcpConnection::close() {
    if (!closed_ && fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    closed_ = true;
}

void TcpConnection::enqueue(const std::vector<std::uint8_t>& data) {
    std::lock_guard<std::mutex> lock(write_mutex_);
    write_buffer_.insert(write_buffer_.end(), data.begin(), data.end());
}

void TcpConnection::sendText(const std::string& text) {
    enqueue(WebSocketCodec::encodeTextFrame(text));
}

bool TcpConnection::hasPendingWrite() const {
    std::lock_guard<std::mutex> lock(write_mutex_);
    return !write_buffer_.empty();
}

void TcpConnection::subscribe(const std::string& symbol) {
    subscribed_symbols_.insert(symbol);
}

bool TcpConnection::subscribed(const std::string& symbol) const {
    return subscribed_symbols_.find(symbol) != subscribed_symbols_.end();
}

} // namespace trading::net
