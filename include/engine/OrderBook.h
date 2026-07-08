#pragma once

#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/Order.h"

namespace trading {

struct PriceLevel {
    Price price{0};
    Quantity quantity{0};
    std::size_t order_count{0};
};

struct MatchResult {
    std::vector<Trade> trades;
    std::optional<Order> resting_order;
    std::vector<Order> updated_orders;
    std::vector<Order> completed_orders;
};

class OrderBook {
public:
    explicit OrderBook(std::string symbol);

    const std::string& symbol() const;

    MatchResult addOrder(const Order& order);
    std::optional<Order> cancelOrder(OrderId order_id);

    std::vector<PriceLevel> topBids(std::size_t depth) const;
    std::vector<PriceLevel> topAsks(std::size_t depth) const;

    std::optional<Order> findOrder(OrderId order_id) const;
    bool empty() const;

private:
    using OrderQueue = std::deque<Order>;
    using BidBook = std::map<Price, OrderQueue, std::greater<Price>>;
    using AskBook = std::map<Price, OrderQueue, std::less<Price>>;

    struct OrderLocation {
        Side side{Side::Buy};
        Price price{0};
    };

    bool crosses(const Order& taker) const;
    OrderQueue& bestOppositeQueue(Side taker_side);
    Price bestOppositePrice(Side taker_side) const;
    void removeEmptyBestLevel(Side taker_side);
    void restOrder(const Order& order);
    std::vector<PriceLevel> collectLevels(const BidBook& book, std::size_t depth) const;
    std::vector<PriceLevel> collectLevels(const AskBook& book, std::size_t depth) const;

    std::string symbol_;
    BidBook bids_;
    AskBook asks_;
    std::unordered_map<OrderId, OrderLocation> order_index_;
    TradeId next_trade_id_{1};
};

} // namespace trading
