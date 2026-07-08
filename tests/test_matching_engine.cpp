#include <cassert>
#include <iostream>

#include "engine/MatchingEngine.h"

namespace {

trading::Order makeOrder(
    trading::OrderId order_id,
    trading::UserId user_id,
    const std::string& symbol,
    trading::Side side,
    trading::Price price,
    trading::Quantity quantity) {
    return trading::Order{
        order_id,
        user_id,
        symbol,
        side,
        price,
        quantity,
        quantity,
        trading::OrderStatus::New,
        1
    };
}

void testSymbolsAreIsolatedAndTradeWorks() {
    trading::MatchingEngine engine;
    engine.accounts().setPosition(200, "AAPL", 10);

    auto msft = engine.submitOrder(makeOrder(1, 100, "MSFT", trading::Side::Buy, 20000, 3));
    assert(msft.ok());
    assert(msft.snapshot.bids.size() == 1);

    auto aapl_sell = engine.submitOrder(makeOrder(2, 200, "AAPL", trading::Side::Sell, 10000, 5));
    assert(aapl_sell.ok());
    auto aapl_buy = engine.submitOrder(makeOrder(3, 101, "AAPL", trading::Side::Buy, 10000, 5));
    assert(aapl_buy.ok());
    assert(aapl_buy.trades.size() == 1);

    const auto aapl_snapshot = engine.getOrderBookSnapshot("AAPL", 5);
    const auto msft_snapshot = engine.getOrderBookSnapshot("MSFT", 5);
    assert(aapl_snapshot.has_value());
    assert(msft_snapshot.has_value());
    assert(aapl_snapshot->bids.empty());
    assert(aapl_snapshot->asks.empty());
    assert(msft_snapshot->bids.size() == 1);
    assert(msft_snapshot->bids[0].quantity == 3);
}

void testPartialFillRestsAndCancelUpdatesStatus() {
    trading::MatchingEngine engine;
    engine.accounts().setPosition(300, "AAPL", 5);

    assert(engine.submitOrder(makeOrder(10, 300, "AAPL", trading::Side::Sell, 10000, 5)).ok());
    auto buy = engine.submitOrder(makeOrder(11, 301, "AAPL", trading::Side::Buy, 10100, 8));
    assert(buy.ok());
    assert(buy.trades.size() == 1);
    assert(buy.order.status == trading::OrderStatus::PartiallyFilled);
    assert(buy.order.remaining_quantity == 3);

    const auto status = engine.getOrderStatus(11);
    assert(status.has_value());
    assert(status->remaining_quantity == 3);

    auto cancel = engine.cancelOrder(11);
    assert(cancel.ok());
    assert(cancel.order.has_value());
    assert(cancel.order->status == trading::OrderStatus::Cancelled);
    assert(engine.getOrderStatus(11)->status == trading::OrderStatus::Cancelled);
}

void testRejectPaths() {
    trading::MatchingEngine engine;

    auto bad_symbol = engine.submitOrder(makeOrder(20, 400, "META", trading::Side::Buy, 10000, 1));
    assert(!bad_symbol.ok());
    assert(bad_symbol.status == trading::EngineStatus::InvalidSymbol);

    auto too_expensive = engine.submitOrder(makeOrder(21, 401, "AAPL", trading::Side::Buy, 10000001, 2));
    assert(!too_expensive.ok());
    assert(too_expensive.status == trading::EngineStatus::InsufficientCash);

    auto no_position = engine.submitOrder(makeOrder(22, 402, "AAPL", trading::Side::Sell, 10000, 1));
    assert(!no_position.ok());
    assert(no_position.status == trading::EngineStatus::InsufficientPosition);
}

} // namespace

int main() {
    testSymbolsAreIsolatedAndTradeWorks();
    testPartialFillRestsAndCancelUpdatesStatus();
    testRejectPaths();
    std::cout << "test_matching_engine passed\n";
    return 0;
}
