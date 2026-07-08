#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "engine/MatchingDispatcher.h"
#include "engine/MatchingEngine.h"
#include "net/EventLoopThreadPool.h"
#include "net/TcpConnection.h"
#include "utils/Metrics.h"

namespace trading::net {

class MessageRouter;

class TcpServer {
public:
    TcpServer(
        std::string host,
        int port,
        MatchingEngine& engine,
        Metrics* metrics = nullptr,
        MatchingDispatcher* dispatcher = nullptr,
        std::size_t io_thread_count = 0,
        PollerType poller_type = PollerType::Poll);
    ~TcpServer();

    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    bool start();
    void stop();
    bool running() const { return running_; }

private:
    bool setupListenSocket();
    bool startSingleThread();
    bool startMultiThread();
    void acceptConnections();
    void acceptConnectionsToSubReactors();
    void registerConnectionInLoop(int fd, EventLoop* loop);
    void handleReadable(TcpConnection& connection);
    void handleWritable(TcpConnection& connection);
    void processConnectionFrames(TcpConnection& connection);
    void sendTextToConnection(int fd, const std::string& text);
    void closeConnection(int fd);
    void closeConnectionInLoop(int fd, EventLoop* loop);

    std::string host_;
    int port_{0};
    int listen_fd_{-1};
    bool running_{false};
    MatchingEngine& engine_;
    Metrics* metrics_{nullptr};
    MatchingDispatcher* dispatcher_{nullptr};
    std::size_t io_thread_count_{0};
    PollerType poller_type_{PollerType::Poll};
    std::unique_ptr<EventLoopThreadPool> thread_pool_;
    std::unique_ptr<MessageRouter> router_;
    std::mutex connections_mutex_;
    std::mutex router_mutex_;
    std::unordered_map<int, std::unique_ptr<TcpConnection>> connections_;
};

} // namespace trading::net
