#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

#include "storage/WAL.h"

namespace {

trading::Order makeOrder(
    trading::OrderId order_id,
    trading::UserId user_id,
    trading::Side side,
    trading::Price price,
    trading::Quantity quantity) {
    return trading::Order{
        order_id,
        user_id,
        "AAPL",
        side,
        price,
        quantity,
        quantity,
        trading::OrderStatus::New,
        123456
    };
}

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

} // namespace

int main() {
    const std::string path = "/tmp/tradingengine_test_wal.jsonl";
    std::remove(path.c_str());

    trading::storage::WAL wal;
    assert(wal.open(path).success);

    const auto order = makeOrder(1, 10, trading::Side::Buy, 10000, 5);
    assert(wal.appendNewOrder(order).success);

    const trading::Trade trade{1, 1, 2, "AAPL", 10000, 3, 123457};
    assert(wal.appendTrade(trade).success);

    trading::Order cancelled = order;
    cancelled.status = trading::OrderStatus::Cancelled;
    cancelled.remaining_quantity = 2;
    assert(wal.appendCancelOrder(cancelled).success);
    assert(wal.appendReject(order, "test reject").success);
    assert(wal.flush().success);
    wal.close();

    const auto events = trading::storage::WAL::readAllEvents(path);
    assert(events.size() == 4);
    assert(contains(events[0], "NEW_ORDER"));
    assert(contains(events[1], "TRADE"));
    assert(contains(events[2], "CANCEL_ORDER"));
    assert(contains(events[3], "ORDER_REJECTED"));

    std::cout << "test_wal passed\n";
    return 0;
}
