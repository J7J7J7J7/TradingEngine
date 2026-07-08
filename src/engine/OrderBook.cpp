#include "engine/OrderBook.h"

#include <algorithm>
#include <stdexcept>

#include "utils/TimeUtil.h"

namespace trading {

OrderBook::OrderBook(std::string symbol) : symbol_(std::move(symbol)) {}

const std::string& OrderBook::symbol() const {
    return symbol_;
}

MatchResult OrderBook::addOrder(const Order& input_order) {
    if (input_order.symbol != symbol_) {
        throw std::invalid_argument("order symbol does not match order book symbol");
    }
    if (input_order.quantity <= 0 || input_order.price <= 0) {
        throw std::invalid_argument("order quantity and price must be positive");
    }

    MatchResult result;
    Order taker = input_order;
    taker.remaining_quantity = taker.remaining_quantity > 0 ? taker.remaining_quantity : taker.quantity;
    taker.status = OrderStatus::New;

    while (taker.remaining_quantity > 0 && crosses(taker)) {
        auto& resting_queue = bestOppositeQueue(taker.side);
        Order& maker = resting_queue.front();

        const Quantity traded_quantity = std::min(taker.remaining_quantity, maker.remaining_quantity);
        const Price traded_price = maker.price;

        taker.remaining_quantity -= traded_quantity;
        maker.remaining_quantity -= traded_quantity;

        Trade trade;
        trade.trade_id = next_trade_id_++;
        trade.buy_order_id = taker.side == Side::Buy ? taker.order_id : maker.order_id;
        trade.sell_order_id = taker.side == Side::Sell ? taker.order_id : maker.order_id;
        trade.symbol = symbol_;
        trade.price = traded_price;
        trade.quantity = traded_quantity;
        trade.created_at = nowMicros();
        result.trades.push_back(trade);

        if (maker.remaining_quantity == 0) {
            maker.status = OrderStatus::Filled;
            result.completed_orders.push_back(maker);
            order_index_.erase(maker.order_id);
            resting_queue.pop_front();
            removeEmptyBestLevel(taker.side);
        } else {
            maker.status = OrderStatus::PartiallyFilled;
            result.updated_orders.push_back(maker);
        }
    }

    if (taker.remaining_quantity == 0) {
        taker.status = OrderStatus::Filled;
        result.completed_orders.push_back(taker);
    } else {
        taker.status = taker.remaining_quantity == taker.quantity
            ? OrderStatus::New
            : OrderStatus::PartiallyFilled;
        restOrder(taker);
        result.resting_order = taker;
    }

    return result;
}

std::optional<Order> OrderBook::cancelOrder(OrderId order_id) {
    const auto index_it = order_index_.find(order_id);
    if (index_it == order_index_.end()) {
        return std::nullopt;
    }

    const OrderLocation location = index_it->second;
    auto cancel_from_queue = [&](auto& book) -> std::optional<Order> {
        auto level_it = book.find(location.price);
        if (level_it == book.end()) {
            return std::nullopt;
        }

        auto& queue = level_it->second;
        auto order_it = std::find_if(queue.begin(), queue.end(), [order_id](const Order& order) {
            return order.order_id == order_id;
        });
        if (order_it == queue.end()) {
            return std::nullopt;
        }

        Order cancelled = *order_it;
        cancelled.status = OrderStatus::Cancelled;
        queue.erase(order_it);
        if (queue.empty()) {
            book.erase(level_it);
        }
        order_index_.erase(order_id);
        return cancelled;
    };

    if (location.side == Side::Buy) {
        return cancel_from_queue(bids_);
    }
    return cancel_from_queue(asks_);
}

std::vector<PriceLevel> OrderBook::topBids(std::size_t depth) const {
    return collectLevels(bids_, depth);
}

std::vector<PriceLevel> OrderBook::topAsks(std::size_t depth) const {
    return collectLevels(asks_, depth);
}

std::optional<Order> OrderBook::findOrder(OrderId order_id) const {
    const auto index_it = order_index_.find(order_id);
    if (index_it == order_index_.end()) {
        return std::nullopt;
    }

    const auto& location = index_it->second;
    const auto find_in_book = [&](const auto& book) -> std::optional<Order> {
        const auto level_it = book.find(location.price);
        if (level_it == book.end()) {
            return std::nullopt;
        }
        const auto& queue = level_it->second;
        const auto order_it = std::find_if(queue.begin(), queue.end(), [order_id](const Order& order) {
            return order.order_id == order_id;
        });
        if (order_it == queue.end()) {
            return std::nullopt;
        }
        return *order_it;
    };

    if (location.side == Side::Buy) {
        return find_in_book(bids_);
    }
    return find_in_book(asks_);
}

bool OrderBook::empty() const {
    return bids_.empty() && asks_.empty();
}

bool OrderBook::crosses(const Order& taker) const {
    if (taker.side == Side::Buy) {
        return !asks_.empty() && taker.price >= asks_.begin()->first;
    }
    return !bids_.empty() && taker.price <= bids_.begin()->first;
}

OrderBook::OrderQueue& OrderBook::bestOppositeQueue(Side taker_side) {
    if (taker_side == Side::Buy) {
        return asks_.begin()->second;
    }
    return bids_.begin()->second;
}

Price OrderBook::bestOppositePrice(Side taker_side) const {
    if (taker_side == Side::Buy) {
        return asks_.begin()->first;
    }
    return bids_.begin()->first;
}

void OrderBook::removeEmptyBestLevel(Side taker_side) {
    if (taker_side == Side::Buy) {
        if (!asks_.empty() && asks_.begin()->second.empty()) {
            asks_.erase(asks_.begin());
        }
        return;
    }
    if (!bids_.empty() && bids_.begin()->second.empty()) {
        bids_.erase(bids_.begin());
    }
}

void OrderBook::restOrder(const Order& order) {
    if (order.side == Side::Buy) {
        bids_[order.price].push_back(order);
    } else {
        asks_[order.price].push_back(order);
    }
    order_index_[order.order_id] = OrderLocation{order.side, order.price};
}

std::vector<PriceLevel> OrderBook::collectLevels(const BidBook& book, std::size_t depth) const {
    std::vector<PriceLevel> levels;
    levels.reserve(depth);

    for (const auto& [price, queue] : book) {
        if (levels.size() == depth) {
            break;
        }
        Quantity quantity = 0;
        for (const auto& order : queue) {
            quantity += order.remaining_quantity;
        }
        levels.push_back(PriceLevel{price, quantity, queue.size()});
    }

    return levels;
}

std::vector<PriceLevel> OrderBook::collectLevels(const AskBook& book, std::size_t depth) const {
    std::vector<PriceLevel> levels;
    levels.reserve(depth);

    for (const auto& [price, queue] : book) {
        if (levels.size() == depth) {
            break;
        }
        Quantity quantity = 0;
        for (const auto& order : queue) {
            quantity += order.remaining_quantity;
        }
        levels.push_back(PriceLevel{price, quantity, queue.size()});
    }

    return levels;
}

} // namespace trading
