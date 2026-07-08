#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

#include "engine/MatchingDispatcher.h"
#include "engine/MatchingEngine.h"
#include "utils/Metrics.h"

namespace trading::net {

class TcpConnection;

class MessageRouter {
public:
    using SendCallback = std::function<void(const std::string& response_json)>;

    explicit MessageRouter(MatchingEngine& engine, Metrics* metrics = nullptr);
    MessageRouter(MatchingEngine& engine, MatchingDispatcher* dispatcher, Metrics* metrics = nullptr);

    std::string route(const std::string& message, TcpConnection* connection = nullptr);
    bool routeAsync(const std::string& message, SendCallback send, TcpConnection* connection = nullptr);

private:
    std::string handleNewOrder(const std::string& message);
    std::string handleCancelOrder(const std::string& message);
    std::string handleQueryOrderBook(const std::string& message);
    std::string handleSubscribeOrderBook(const std::string& message, TcpConnection* connection);
    std::string handleInitPosition(const std::string& message);

    MatchingEngine& engine_;
    MatchingDispatcher* dispatcher_{nullptr};
    Metrics* metrics_{nullptr};
    std::mutex order_symbols_mutex_;
    std::unordered_map<OrderId, std::string> async_order_symbols_;
    std::atomic<std::uint64_t> next_request_id_{1};
    std::atomic<OrderId> next_order_id_{10001};
};

} // namespace trading::net
