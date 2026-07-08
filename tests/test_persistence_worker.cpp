#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "storage/PersistenceWorker.h"

namespace {

std::string readFile(const std::string& path) {
    std::ifstream input(path);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

trading::Order makeOrder(trading::OrderId order_id, trading::Side side) {
    return trading::Order{
        order_id,
        10,
        "AAPL",
        side,
        10000,
        5,
        5,
        trading::OrderStatus::New,
        123456
    };
}

} // namespace

int main() {
    const std::string path = "/tmp/tradingengine_persistence_mock.log";
    std::remove(path.c_str());

    trading::storage::PersistenceWorker worker(path);
    assert(worker.start());

    const auto order = makeOrder(1, trading::Side::Buy);
    worker.submitOrderEvent(order);

    const trading::Trade trade{1, 1, 2, "AAPL", 10000, 3, 123457};
    worker.submitTradeEvent(trade);

    trading::Order cancelled = order;
    cancelled.status = trading::OrderStatus::Cancelled;
    worker.submitCancelEvent(cancelled);
    worker.submitRejectEvent(order, "mock reject");
    worker.stop();

    const std::string content = readFile(path);
    assert(content.find("ORDER") != std::string::npos);
    assert(content.find("TRADE") != std::string::npos);
    assert(content.find("CANCEL") != std::string::npos);
    assert(content.find("REJECT") != std::string::npos);
    assert(content.find("mock reject") != std::string::npos);

    std::cout << "test_persistence_worker passed\n";
    return 0;
}
