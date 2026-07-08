#include <cassert>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

#include "engine/MatchingDispatcher.h"
#include "net/MessageRouter.h"

namespace {

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

} // namespace

int main() {
    trading::MatchingEngine engine;
    trading::MatchingDispatcher dispatcher(engine);
    dispatcher.registerSymbol("AAPL");
    dispatcher.start();
    trading::net::MessageRouter router(engine, &dispatcher);

    std::mutex mutex;
    std::condition_variable cv;
    std::vector<std::string> responses;
    auto send = [&](const std::string& response) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            responses.push_back(response);
        }
        cv.notify_one();
    };

    router.routeAsync(
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"AAPL\",\"quantity\":10000}",
        send);
    router.routeAsync(
        "{\"type\":\"new_order\",\"user_id\":2,\"symbol\":\"AAPL\",\"side\":\"SELL\",\"price\":102.00,\"quantity\":10}",
        send);
    router.routeAsync(
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"BAD\",\"quantity\":10000}",
        send);
    router.routeAsync(
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"AAPL\",\"quantity\":0}",
        send);
    router.routeAsync(
        "{\"type\":\"new_order\",\"user_id\":1,\"symbol\":\"AAPL\",\"side\":\"BUY\",\"price\":101.25,\"quantity\":10}",
        send);
    router.routeAsync("{\"type\":\"query_orderbook\",\"symbol\":\"AAPL\",\"depth\":5}", send);
    router.routeAsync("{\"type\":\"cancel_order\",\"user_id\":1,\"order_id\":10001}", send);
    router.routeAsync("{\"type\":\"new_order\",\"user_id\":1,\"symbol\":\"BAD\",\"side\":\"BUY\",\"price\":1,\"quantity\":1}", send);

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return responses.size() == 8; });
    }

    bool saw_init = false;
    bool saw_order = false;
    bool saw_snapshot = false;
    bool saw_cancel = false;
    bool saw_error = false;
    bool saw_bad_quantity = false;
    for (const auto& response : responses) {
        saw_init = saw_init || contains(response, "\"type\":\"init_position_result\"") &&
            contains(response, "\"success\":true");
        saw_order = saw_order || contains(response, "\"type\":\"order_result\"");
        saw_snapshot = saw_snapshot || contains(response, "\"type\":\"orderbook_snapshot\"");
        saw_cancel = saw_cancel || contains(response, "\"type\":\"cancel_result\"");
        saw_error = saw_error || contains(response, "invalid symbol");
        saw_bad_quantity = saw_bad_quantity || contains(response, "\"error_code\":\"INVALID_QUANTITY\"");
    }
    assert(saw_init);
    assert(saw_order);
    assert(saw_snapshot);
    assert(saw_cancel);
    assert(saw_error);
    assert(saw_bad_quantity);

    dispatcher.stop();
    std::cout << "test_message_router_async passed\n";
    return 0;
}
