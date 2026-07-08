#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "engine/Order.h"

namespace trading {

enum class MatchingRequestType {
    NewOrder,
    CancelOrder,
    QueryOrderBook,
    SubscribeOrderBook,
    Stop
};

struct MatchingResponse {
    std::uint64_t request_id{0};
    bool success{false};
    std::string response_json;
    std::string error_message;
    std::string symbol;
    OrderId order_id{0};
};

struct MatchingRequest {
    using Callback = std::function<void(const std::string& response_json)>;

    std::uint64_t request_id{0};
    std::uint64_t connection_id{0};
    MatchingRequestType type{MatchingRequestType::NewOrder};
    UserId user_id{0};
    OrderId order_id{0};
    std::string symbol;
    Side side{Side::Buy};
    Price price{0};
    Quantity quantity{0};
    std::size_t depth{5};
    std::string raw_payload;
    Callback callback;

    static MatchingRequest newOrder(
        std::uint64_t request_id,
        UserId user_id,
        OrderId order_id,
        std::string symbol,
        Side side,
        Price price,
        Quantity quantity,
        Callback callback);

    static MatchingRequest cancelOrder(
        std::uint64_t request_id,
        UserId user_id,
        OrderId order_id,
        std::string symbol,
        Callback callback);

    static MatchingRequest queryOrderBook(
        std::uint64_t request_id,
        std::string symbol,
        std::size_t depth,
        Callback callback);
};

} // namespace trading
