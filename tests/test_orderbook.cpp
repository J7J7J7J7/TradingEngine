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

void testRestingLevelsAreSorted() {
    trading::OrderBook book("AAPL");

    book.addOrder(makeOrder(1, 1, trading::Side::Buy, 10000, 10, 1));
    book.addOrder(makeOrder(2, 1, trading::Side::Buy, 10100, 20, 2));
    book.addOrder(makeOrder(3, 1, trading::Side::Sell, 10300, 30, 3));
    book.addOrder(makeOrder(4, 1, trading::Side::Sell, 10200, 40, 4));

    const auto bids = book.topBids(5);
    const auto asks = book.topAsks(5);

    assert(bids.size() == 2);
    assert(bids[0].price == 10100);
    assert(bids[0].quantity == 20);
    assert(bids[1].price == 10000);

    assert(asks.size() == 2);
    assert(asks[0].price == 10200);
    assert(asks[0].quantity == 40);
    assert(asks[1].price == 10300);
}

void testCancelRestingOrder() {
    trading::OrderBook book("AAPL");

    book.addOrder(makeOrder(10, 1, trading::Side::Buy, 10000, 10, 1));
    book.addOrder(makeOrder(11, 1, trading::Side::Buy, 10000, 15, 2));

    const auto cancelled = book.cancelOrder(10);
    assert(cancelled.has_value());
    assert(cancelled->status == trading::OrderStatus::Cancelled);
    assert(cancelled->remaining_quantity == 10);

    const auto bids = book.topBids(5);
    assert(bids.size() == 1);
    assert(bids[0].price == 10000);
    assert(bids[0].quantity == 15);
    assert(bids[0].order_count == 1);

    assert(!book.cancelOrder(10).has_value());
}

} // namespace

int main() {
    testRestingLevelsAreSorted();
    testCancelRestingOrder();
    std::cout << "test_orderbook passed\n";
    return 0;
}
