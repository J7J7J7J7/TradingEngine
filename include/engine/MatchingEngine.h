#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/AccountManager.h"
#include "engine/OrderBook.h"

namespace trading::storage {
class PersistenceWorker;
class WAL;
} // namespace trading::storage

namespace trading {

enum class EngineStatus {
    Ok,
    InvalidSymbol,
    InvalidOrder,
    OrderNotFound,
    InsufficientCash,
    InsufficientPosition,
    AccountError
};

struct OrderBookSnapshot {
    std::string symbol;
    std::vector<PriceLevel> bids;
    std::vector<PriceLevel> asks;
};

struct SubmitOrderResult {
    EngineStatus status{EngineStatus::Ok};
    std::string message{"OK"};
    Order order;
    std::vector<Trade> trades;
    OrderBookSnapshot snapshot;

    bool ok() const { return status == EngineStatus::Ok; }
};

struct CancelOrderResult {
    EngineStatus status{EngineStatus::Ok};
    std::string message{"OK"};
    std::optional<Order> order;
    OrderBookSnapshot snapshot;

    bool ok() const { return status == EngineStatus::Ok; }
};

class MatchingEngine {
public:
    MatchingEngine();

    bool registerSymbol(const std::string& symbol);
    SubmitOrderResult submitOrder(Order order);
    CancelOrderResult cancelOrder(OrderId order_id);
    std::optional<OrderBookSnapshot> getOrderBookSnapshot(const std::string& symbol, std::size_t depth) const;
    std::optional<Order> getOrderStatus(OrderId order_id) const;
    std::vector<Trade> getTrades(const std::string& symbol = "") const;

    AccountManager& accounts();
    const AccountManager& accounts() const;
    void setWAL(storage::WAL* wal);
    void setPersistenceWorker(storage::PersistenceWorker* persistence_worker);

private:
    OrderBookSnapshot snapshotFor(const std::string& symbol, std::size_t depth) const;
    void updateOrderIndexAfterMatch(const Order& submitted_order, const MatchResult& match_result);
    void recordNewOrder(const Order& order);
    void recordReject(const Order& order, const std::string& reason);
    void recordTrade(const Trade& trade);
    void recordCancel(const Order& order);
    static EngineStatus accountErrorToStatus(const std::string& message);

    std::unordered_map<std::string, OrderBook> books_;
    std::unordered_map<OrderId, std::string> order_symbols_;
    std::unordered_map<OrderId, Order> orders_;
    std::vector<Trade> trades_;
    AccountManager account_manager_;
    storage::WAL* wal_{nullptr};
    storage::PersistenceWorker* persistence_worker_{nullptr};
};

} // namespace trading
