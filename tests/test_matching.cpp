#include <cassert>
#include <iostream>

#include "engine/OrderBook.h"

namespace {

trading::Order makeOrder(
    trading::OrderId order_id,
    trading::UserId user_id,
    trading::Side side,
    trading::Price price,
    trading::Quantity quantity,
    trading::Timestamp timestamp) {
    return trading::Order{
        order_id,
        user_id,
        "AAPL",
        side,
        price,
        quantity,
        quantity,
        trading::OrderStatus::New,
        timestamp
    };
}

void testCrossingOrderTradesAtMakerPrice() {
    trading::OrderBook book("AAPL");

    book.addOrder(makeOrder(1, 100, trading::Side::Sell, 10000, 10, 1));
    const auto result = book.addOrder(makeOrder(2, 101, trading::Side::Buy, 10100, 4, 2));

    assert(result.trades.size() == 1);
    assert(result.trades[0].buy_order_id == 2);
    assert(result.trades[0].sell_order_id == 1);
    assert(result.trades[0].price == 10000);
    assert(result.trades[0].quantity == 4);

    const auto asks = book.topAsks(5);
    assert(asks.size() == 1);
    assert(asks[0].price == 10000);
    assert(asks[0].quantity == 6);
}

void testPriceTimePriority() {
    trading::OrderBook book("AAPL");

    book.addOrder(makeOrder(1, 100, trading::Side::Sell, 10000, 5, 1));
    book.addOrder(makeOrder(2, 101, trading::Side::Sell, 10000, 5, 2));

    const auto result = book.addOrder(makeOrder(3, 102, trading::Side::Buy, 10000, 7, 3));
    assert(result.trades.size() == 2);
    assert(result.trades[0].sell_order_id == 1);
    assert(result.trades[0].quantity == 5);
    assert(result.trades[1].sell_order_id == 2);
    assert(result.trades[1].quantity == 2);

    const auto asks = book.topAsks(5);
    assert(asks.size() == 1);
    assert(asks[0].quantity == 3);

    const auto second_order = book.findOrder(2);
    assert(second_order.has_value());
    assert(second_order->remaining_quantity == 3);
    assert(second_order->status == trading::OrderStatus::PartiallyFilled);
}

void testPartialTakerRests() {
    trading::OrderBook book("AAPL");

    book.addOrder(makeOrder(1, 100, trading::Side::Sell, 10000, 5, 1));
    const auto result = book.addOrder(makeOrder(2, 101, trading::Side::Buy, 10100, 8, 2));

    assert(result.trades.size() == 1);
    assert(result.resting_order.has_value());
    assert(result.resting_order->order_id == 2);
    assert(result.resting_order->remaining_quantity == 3);
    assert(result.resting_order->status == trading::OrderStatus::PartiallyFilled);

    const auto bids = book.topBids(5);
    assert(bids.size() == 1);
    assert(bids[0].price == 10100);
    assert(bids[0].quantity == 3);
    assert(book.topAsks(5).empty());
}

} // namespace

int main() {
    testCrossingOrderTradesAtMakerPrice();
    testPriceTimePriority();
    testPartialTakerRests();
    std::cout << "test_matching passed\n";
    return 0;
}
