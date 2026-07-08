#include "engine/MatchingEngine.h"

#include <algorithm>

#include "storage/PersistenceWorker.h"
#include "storage/WAL.h"
#include "utils/TimeUtil.h"

namespace trading {

namespace {

bool isActive(const Order& order) {
    return order.status == OrderStatus::New || order.status == OrderStatus::PartiallyFilled;
}

} // namespace

MatchingEngine::MatchingEngine() {
    registerSymbol("AAPL");
    registerSymbol("MSFT");
    registerSymbol("TSLA");
    registerSymbol("NVDA");
}

bool MatchingEngine::registerSymbol(const std::string& symbol) {
    if (symbol.empty()) {
        return false;
    }
    auto [_, inserted] = books_.try_emplace(symbol, symbol);
    return inserted;
}

SubmitOrderResult MatchingEngine::submitOrder(Order order) {
    auto book_it = books_.find(order.symbol);
    if (book_it == books_.end()) {
        order.status = OrderStatus::Rejected;
        recordReject(order, "invalid symbol");
        return {EngineStatus::InvalidSymbol, "invalid symbol", order, {}, {}};
    }
    if (order.order_id == 0 || order.user_id == 0 || order.price <= 0 || order.quantity <= 0) {
        order.status = OrderStatus::Rejected;
        recordReject(order, "invalid order");
        return {EngineStatus::InvalidOrder, "invalid order", order, {}, snapshotFor(order.symbol, 5)};
    }
    if (orders_.find(order.order_id) != orders_.end()) {
        order.status = OrderStatus::Rejected;
        recordReject(order, "duplicate order_id");
        return {EngineStatus::InvalidOrder, "duplicate order_id", order, {}, snapshotFor(order.symbol, 5)};
    }

    order.remaining_quantity = order.quantity;
    order.status = OrderStatus::New;
    if (order.created_at == 0) {
        order.created_at = nowMicros();
    }

    const AccountOperationResult freeze_result = account_manager_.freezeForOrder(order);
    if (!freeze_result.success) {
        order.status = OrderStatus::Rejected;
        recordReject(order, freeze_result.message);
        return {
            accountErrorToStatus(freeze_result.message),
            freeze_result.message,
            order,
            {},
            snapshotFor(order.symbol, 5)
        };
    }

    // Insert before matching so account settlement can resolve both taker and maker users.
    orders_[order.order_id] = order;
    order_symbols_[order.order_id] = order.symbol;
    recordNewOrder(order);

    MatchResult match_result = book_it->second.addOrder(order);
    for (const Trade& trade : match_result.trades) {
        const Order& buy_order = orders_.at(trade.buy_order_id);
        const Order& sell_order = orders_.at(trade.sell_order_id);
        account_manager_.applyTrade(trade, buy_order, sell_order);
        trades_.push_back(trade);
        recordTrade(trade);
    }

    updateOrderIndexAfterMatch(order, match_result);

    SubmitOrderResult result;
    result.status = EngineStatus::Ok;
    result.message = "OK";
    result.order = orders_.at(order.order_id);
    result.trades = match_result.trades;
    result.snapshot = snapshotFor(order.symbol, 5);
    return result;
}

CancelOrderResult MatchingEngine::cancelOrder(OrderId order_id) {
    const auto order_it = orders_.find(order_id);
    if (order_it == orders_.end()) {
        return {EngineStatus::OrderNotFound, "order not found", std::nullopt, {}};
    }

    const Order current_order = order_it->second;
    if (!isActive(current_order) || current_order.remaining_quantity <= 0) {
        return {
            EngineStatus::OrderNotFound,
            "order has no cancellable remaining quantity",
            current_order,
            snapshotFor(current_order.symbol, 5)
        };
    }

    auto book_it = books_.find(current_order.symbol);
    if (book_it == books_.end()) {
        return {EngineStatus::InvalidSymbol, "invalid symbol", current_order, {}};
    }

    std::optional<Order> cancelled = book_it->second.cancelOrder(order_id);
    if (!cancelled.has_value()) {
        return {
            EngineStatus::OrderNotFound,
            "order not found in order book",
            current_order,
            snapshotFor(current_order.symbol, 5)
        };
    }

    const AccountOperationResult release_result = account_manager_.releaseForCancel(*cancelled);
    if (!release_result.success) {
        return {
            EngineStatus::AccountError,
            release_result.message,
            cancelled,
            snapshotFor(cancelled->symbol, 5)
        };
    }

    orders_[order_id] = *cancelled;
    recordCancel(*cancelled);
    CancelOrderResult result;
    result.status = EngineStatus::Ok;
    result.message = "OK";
    result.order = cancelled;
    result.snapshot = snapshotFor(cancelled->symbol, 5);
    return result;
}

std::optional<OrderBookSnapshot> MatchingEngine::getOrderBookSnapshot(
    const std::string& symbol,
    std::size_t depth) const {
    if (books_.find(symbol) == books_.end()) {
        return std::nullopt;
    }
    return snapshotFor(symbol, depth);
}

std::optional<Order> MatchingEngine::getOrderStatus(OrderId order_id) const {
    const auto it = orders_.find(order_id);
    if (it == orders_.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::vector<Trade> MatchingEngine::getTrades(const std::string& symbol) const {
    if (symbol.empty()) {
        return trades_;
    }

    std::vector<Trade> filtered;
    for (const Trade& trade : trades_) {
        if (trade.symbol == symbol) {
            filtered.push_back(trade);
        }
    }
    return filtered;
}

AccountManager& MatchingEngine::accounts() {
    return account_manager_;
}

const AccountManager& MatchingEngine::accounts() const {
    return account_manager_;
}

void MatchingEngine::setWAL(storage::WAL* wal) {
    wal_ = wal;
}

void MatchingEngine::setPersistenceWorker(storage::PersistenceWorker* persistence_worker) {
    persistence_worker_ = persistence_worker;
}

OrderBookSnapshot MatchingEngine::snapshotFor(const std::string& symbol, std::size_t depth) const {
    OrderBookSnapshot snapshot;
    snapshot.symbol = symbol;
    const auto book_it = books_.find(symbol);
    if (book_it == books_.end()) {
        return snapshot;
    }
    snapshot.bids = book_it->second.topBids(depth);
    snapshot.asks = book_it->second.topAsks(depth);
    return snapshot;
}

void MatchingEngine::updateOrderIndexAfterMatch(const Order& submitted_order, const MatchResult& match_result) {
    for (const Order& order : match_result.updated_orders) {
        orders_[order.order_id] = order;
        order_symbols_[order.order_id] = order.symbol;
    }
    for (const Order& order : match_result.completed_orders) {
        orders_[order.order_id] = order;
        order_symbols_[order.order_id] = order.symbol;
    }
    if (match_result.resting_order.has_value()) {
        orders_[match_result.resting_order->order_id] = *match_result.resting_order;
        order_symbols_[match_result.resting_order->order_id] = match_result.resting_order->symbol;
        return;
    }
    if (orders_.at(submitted_order.order_id).remaining_quantity == submitted_order.quantity) {
        Order filled = submitted_order;
        filled.remaining_quantity = 0;
        filled.status = OrderStatus::Filled;
        orders_[submitted_order.order_id] = filled;
    }
}

void MatchingEngine::recordNewOrder(const Order& order) {
    if (wal_ != nullptr) {
        (void)wal_->appendNewOrder(order);
    }
    if (persistence_worker_ != nullptr) {
        persistence_worker_->submitOrderEvent(order);
    }
}

void MatchingEngine::recordReject(const Order& order, const std::string& reason) {
    if (wal_ != nullptr) {
        (void)wal_->appendReject(order, reason);
    }
    if (persistence_worker_ != nullptr) {
        persistence_worker_->submitRejectEvent(order, reason);
    }
}

void MatchingEngine::recordTrade(const Trade& trade) {
    if (wal_ != nullptr) {
        (void)wal_->appendTrade(trade);
    }
    if (persistence_worker_ != nullptr) {
        persistence_worker_->submitTradeEvent(trade);
    }
}

void MatchingEngine::recordCancel(const Order& order) {
    if (wal_ != nullptr) {
        (void)wal_->appendCancelOrder(order);
    }
    if (persistence_worker_ != nullptr) {
        persistence_worker_->submitCancelEvent(order);
    }
}

EngineStatus MatchingEngine::accountErrorToStatus(const std::string& message) {
    if (message.find("cash") != std::string::npos) {
        return EngineStatus::InsufficientCash;
    }
    if (message.find("position") != std::string::npos) {
        return EngineStatus::InsufficientPosition;
    }
    return EngineStatus::AccountError;
}

} // namespace trading
