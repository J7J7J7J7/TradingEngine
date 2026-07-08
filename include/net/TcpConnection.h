#pragma once

#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace trading::net {

class EventLoop;

class TcpConnection {
public:
    explicit TcpConnection(std::int32_t fd) : fd_(fd) {}
    ~TcpConnection();

    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    std::int32_t fd() const { return fd_; }
    bool websocketReady() const { return websocket_ready_; }
    void markWebSocketReady() { websocket_ready_ = true; }
    bool closed() const { return closed_; }
    void close();

    std::string& handshakeBuffer() { return handshake_buffer_; }
    std::vector<std::uint8_t>& readBuffer() { return read_buffer_; }
    std::vector<std::uint8_t>& writeBuffer() { return write_buffer_; }
    std::mutex& writeMutex() { return write_mutex_; }
    void enqueue(const std::vector<std::uint8_t>& data);
    void sendText(const std::string& text);
    bool hasPendingWrite() const;
    void subscribe(const std::string& symbol);
    bool subscribed(const std::string& symbol) const;
    void setLoop(EventLoop* loop) { loop_ = loop; }
    EventLoop* loop() const { return loop_; }

private:
    std::int32_t fd_{-1};
    bool websocket_ready_{false};
    bool closed_{false};
    std::string handshake_buffer_;
    std::vector<std::uint8_t> read_buffer_;
    std::vector<std::uint8_t> write_buffer_;
    mutable std::mutex write_mutex_;
    std::set<std::string> subscribed_symbols_;
    EventLoop* loop_{nullptr};
};

} // namespace trading::net
