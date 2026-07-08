#pragma once

#include <cstdint>
#include <string>

namespace trading {

using OrderId = std::uint64_t;
using TradeId = std::uint64_t;
using UserId = std::uint64_t;
using Price = std::int64_t;     // cents, e.g. 100.25 USD => 10025
using Quantity = std::int64_t;  // shares
using Timestamp = std::int64_t; // Unix timestamp in microseconds

enum class Side {
    Buy,
    Sell
};

enum class OrderStatus {
    New,
    PartiallyFilled,
    Filled,
    Cancelled,
    Rejected
};

struct Order {
    OrderId order_id{0};
    UserId user_id{0};
    std::string symbol;
    Side side{Side::Buy};
    Price price{0};
    Quantity quantity{0};
    Quantity remaining_quantity{0};
    OrderStatus status{OrderStatus::New};
    Timestamp created_at{0};
};

struct Trade {
    TradeId trade_id{0};
    OrderId buy_order_id{0};
    OrderId sell_order_id{0};
    std::string symbol;
    Price price{0};
    Quantity quantity{0};
    Timestamp created_at{0};
};

inline const char* toString(Side side) {
    return side == Side::Buy ? "BUY" : "SELL";
}

inline const char* toString(OrderStatus status) {
    switch (status) {
        case OrderStatus::New:
            return "NEW";
        case OrderStatus::PartiallyFilled:
            return "PARTIALLY_FILLED";
        case OrderStatus::Filled:
            return "FILLED";
        case OrderStatus::Cancelled:
            return "CANCELLED";
        case OrderStatus::Rejected:
            return "REJECTED";
    }
    return "UNKNOWN";
}

} // namespace trading
