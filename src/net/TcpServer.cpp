#include "net/TcpServer.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

#include "net/EventLoop.h"
#include "net/MessageRouter.h"
#include "net/WebSocket.h"

namespace trading::net {

namespace {

bool setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

} // namespace

TcpServer::TcpServer(
    std::string host,
    int port,
    MatchingEngine& engine,
    Metrics* metrics,
    MatchingDispatcher* dispatcher,
    std::size_t io_thread_count,
    PollerType poller_type)
    : host_(std::move(host)),
      port_(port),
      engine_(engine),
      metrics_(metrics),
      dispatcher_(dispatcher),
      io_thread_count_(io_thread_count),
      poller_type_(poller_type) {}

TcpServer::~TcpServer() {
    stop();
}

bool TcpServer::start() {
    if (!setupListenSocket()) {
        return false;
    }

    if (io_thread_count_ > 0) {
        return startMultiThread();
    }
    return startSingleThread();
}

bool TcpServer::startSingleThread() {
    running_ = true;
    router_ = std::make_unique<MessageRouter>(engine_, dispatcher_, metrics_);
    while (running_) {
        std::vector<pollfd> fds;
        fds.push_back(pollfd{listen_fd_, POLLIN, 0});
        {
            std::lock_guard<std::mutex> lock(connections_mutex_);
            for (const auto& [fd, connection] : connections_) {
                short events = POLLIN;
                if (connection->hasPendingWrite()) {
                    events |= POLLOUT;
                }
                fds.push_back(pollfd{fd, events, 0});
            }
        }

        const int ready = ::poll(fds.data(), fds.size(), 1000);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (ready == 0) {
            continue;
        }

        std::vector<int> to_close;
        if ((fds[0].revents & POLLIN) != 0) {
            acceptConnections();
        }

        for (std::size_t i = 1; i < fds.size(); ++i) {
            const int fd = fds[i].fd;
            TcpConnection* connection_ptr = nullptr;
            {
                std::lock_guard<std::mutex> lock(connections_mutex_);
                auto it = connections_.find(fd);
                if (it != connections_.end()) {
                    connection_ptr = it->second.get();
                }
            }
            if (connection_ptr == nullptr) {
                continue;
            }
            TcpConnection& connection = *connection_ptr;
            if ((fds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                to_close.push_back(fd);
                continue;
            }
            if ((fds[i].revents & POLLIN) != 0) {
                handleReadable(connection);
            }
            if (!connection.closed() && (fds[i].revents & POLLOUT) != 0) {
                handleWritable(connection);
            }
            if (connection.closed()) {
                to_close.push_back(fd);
                continue;
            }

            processConnectionFrames(connection);
        }

        for (int fd : to_close) {
            closeConnection(fd);
        }
    }

    return true;
}

bool TcpServer::startMultiThread() {
    thread_pool_ = std::make_unique<EventLoopThreadPool>(io_thread_count_, poller_type_);
    thread_pool_->start();
    router_ = std::make_unique<MessageRouter>(engine_, dispatcher_, metrics_);

    running_ = true;
    while (running_) {
        pollfd pfd{listen_fd_, POLLIN, 0};
        const int ready = ::poll(&pfd, 1, 1000);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (ready == 0) {
            continue;
        }
        if ((pfd.revents & POLLIN) != 0) {
            acceptConnectionsToSubReactors();
        }
    }
    return true;
}

void TcpServer::stop() {
    running_ = false;
    if (thread_pool_) {
        thread_pool_->stop();
        thread_pool_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(connections_mutex_);
        for (auto& [_, connection] : connections_) {
            connection->close();
            if (metrics_ != nullptr) {
                metrics_->decrementActiveConnections();
            }
        }
        connections_.clear();
    }
    if (listen_fd_ >= 0) {
        ::close(listen_fd_);
        listen_fd_ = -1;
    }
}

bool TcpServer::setupListenSocket() {
    listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        return false;
    }

    int yes = 1;
    (void)::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (!setNonBlocking(listen_fd_)) {
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port_));
    if (::inet_pton(AF_INET, host_.c_str(), &addr.sin_addr) != 1) {
        return false;
    }

    if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        return false;
    }
    return ::listen(listen_fd_, SOMAXCONN) == 0;
}

void TcpServer::acceptConnections() {
    for (;;) {
        sockaddr_in client_addr{};
        socklen_t len = sizeof(client_addr);
        const int client_fd = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&client_addr), &len);
        if (client_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }
            return;
        }
        (void)setNonBlocking(client_fd);
        std::lock_guard<std::mutex> lock(connections_mutex_);
        connections_[client_fd] = std::make_unique<TcpConnection>(client_fd);
        if (metrics_ != nullptr) {
            metrics_->incrementActiveConnections();
            metrics_->incrementTotalConnections();
        }
    }
}

void TcpServer::acceptConnectionsToSubReactors() {
    for (;;) {
        sockaddr_in client_addr{};
        socklen_t len = sizeof(client_addr);
        const int client_fd = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&client_addr), &len);
        if (client_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }
            return;
        }
        (void)setNonBlocking(client_fd);
        EventLoop* loop = thread_pool_ ? thread_pool_->getNextLoop() : nullptr;
        if (loop == nullptr) {
            ::close(client_fd);
            continue;
        }
        if (metrics_ != nullptr) {
            metrics_->incrementActiveConnections();
            metrics_->incrementTotalConnections();
        }
        loop->runInLoop([this, client_fd, loop] {
            registerConnectionInLoop(client_fd, loop);
        });
    }
}

void TcpServer::registerConnectionInLoop(int fd, EventLoop* loop) {
    auto connection = std::make_unique<TcpConnection>(fd);
    connection->setLoop(loop);
    {
        std::lock_guard<std::mutex> lock(connections_mutex_);
        connections_[fd] = std::move(connection);
    }

    loop->addConnection(
        fd,
        [this, loop](int active_fd) {
            TcpConnection* connection = nullptr;
            {
                std::lock_guard<std::mutex> lock(connections_mutex_);
                const auto it = connections_.find(active_fd);
                if (it != connections_.end()) {
                    connection = it->second.get();
                }
            }
            if (connection != nullptr) {
                handleReadable(*connection);
                if (connection->closed()) {
                    closeConnectionInLoop(active_fd, loop);
                }
            }
        },
        [this, loop](int active_fd) {
            TcpConnection* connection = nullptr;
            {
                std::lock_guard<std::mutex> lock(connections_mutex_);
                const auto it = connections_.find(active_fd);
                if (it != connections_.end()) {
                    connection = it->second.get();
                }
            }
            if (connection != nullptr) {
                handleWritable(*connection);
                if (connection->closed()) {
                    closeConnectionInLoop(active_fd, loop);
                }
            }
        });
}

void TcpServer::handleReadable(TcpConnection& connection) {
    std::array<char, 4096> buffer{};
    for (;;) {
        const ssize_t n = ::recv(connection.fd(), buffer.data(), buffer.size(), 0);
        if (n > 0) {
            if (!connection.websocketReady()) {
                connection.handshakeBuffer().append(buffer.data(), static_cast<std::size_t>(n));
                const auto end = connection.handshakeBuffer().find("\r\n\r\n");
                if (end != std::string::npos) {
                    if (!WebSocketCodec::isUpgradeRequest(connection.handshakeBuffer())) {
                        connection.close();
                        return;
                    }
                    const auto key = WebSocketCodec::extractKey(connection.handshakeBuffer());
                    if (!key.has_value()) {
                        connection.close();
                        return;
                    }
                    const std::string response = WebSocketCodec::handshakeResponse(*key);
                    connection.enqueue(std::vector<std::uint8_t>(response.begin(), response.end()));
                    connection.markWebSocketReady();
                    if (connection.loop() != nullptr) {
                        connection.loop()->updateConnection(connection.fd(), true);
                    }
                }
            } else {
                auto& read_buffer = connection.readBuffer();
                read_buffer.insert(read_buffer.end(), buffer.begin(), buffer.begin() + n);
            }
            continue;
        }
        if (n == 0) {
            connection.close();
            return;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            processConnectionFrames(connection);
            return;
        }
        connection.close();
        return;
    }
}

void TcpServer::handleWritable(TcpConnection& connection) {
    auto& buffer = connection.writeBuffer();
    std::lock_guard<std::mutex> lock(connection.writeMutex());
    while (!buffer.empty()) {
        const ssize_t n = ::send(connection.fd(), buffer.data(), buffer.size(), 0);
        if (n > 0) {
            buffer.erase(buffer.begin(), buffer.begin() + n);
            if (buffer.empty() && connection.loop() != nullptr) {
                connection.loop()->updateConnection(connection.fd(), false);
            }
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        }
        connection.close();
        return;
    }
}

void TcpServer::processConnectionFrames(TcpConnection& connection) {
    while (!connection.closed() && connection.websocketReady()) {
        auto frame = WebSocketCodec::decodeFrame(connection.readBuffer());
        if (!frame.has_value()) {
            break;
        }
        if (frame->opcode == WebSocketOpcode::Close) {
            connection.enqueue(WebSocketCodec::encodeCloseFrame());
            connection.close();
            break;
        }
        if (frame->opcode == WebSocketOpcode::Ping) {
            connection.enqueue(WebSocketCodec::encodePongFrame(frame->payload));
            continue;
        }
        if (frame->opcode != WebSocketOpcode::Text) {
            continue;
        }
        if (metrics_ != nullptr) {
            metrics_->incrementTotalMessages();
        }
        std::string response;
        if (dispatcher_ != nullptr) {
            const int fd = connection.fd();
            router_->routeAsync(
                frame->payload,
                [this, fd](const std::string& response_json) {
                    sendTextToConnection(fd, response_json);
                },
                &connection);
            continue;
        } else {
            // MatchingEngine is still synchronous; serialize router access until per-symbol queues arrive.
            std::lock_guard<std::mutex> lock(router_mutex_);
            response = router_->route(frame->payload, &connection);
        }
        connection.enqueue(WebSocketCodec::encodeTextFrame(response));
        if (connection.loop() != nullptr) {
            connection.loop()->updateConnection(connection.fd(), true);
        }
    }
}

void TcpServer::sendTextToConnection(int fd, const std::string& text) {
    EventLoop* loop = nullptr;
    {
        std::lock_guard<std::mutex> lock(connections_mutex_);
        const auto it = connections_.find(fd);
        if (it == connections_.end() || it->second->closed()) {
            return;
        }
        loop = it->second->loop();
    }

    auto send_task = [this, fd, text] {
        TcpConnection* connection = nullptr;
        {
            std::lock_guard<std::mutex> lock(connections_mutex_);
            const auto it = connections_.find(fd);
            if (it != connections_.end() && !it->second->closed()) {
                connection = it->second.get();
            }
        }
        if (connection == nullptr) {
            return;
        }
        connection->sendText(text);
        if (connection->loop() != nullptr) {
            connection->loop()->updateConnection(fd, true);
        }
    };

    if (loop != nullptr) {
        loop->runInLoop(std::move(send_task));
    } else {
        send_task();
    }
}

void TcpServer::closeConnection(int fd) {
    std::lock_guard<std::mutex> lock(connections_mutex_);
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        it->second->close();
        connections_.erase(it);
        if (metrics_ != nullptr) {
            metrics_->decrementActiveConnections();
        }
    }
}

void TcpServer::closeConnectionInLoop(int fd, EventLoop* loop) {
    if (loop != nullptr) {
        loop->removeConnection(fd);
    }
    closeConnection(fd);
}

} // namespace trading::net
