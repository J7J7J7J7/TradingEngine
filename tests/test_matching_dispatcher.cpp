#include <cassert>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

#include "engine/MatchingDispatcher.h"

namespace {

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

} // namespace

int main() {
    trading::MatchingEngine engine;
    trading::MatchingDispatcher dispatcher(engine);
    assert(dispatcher.registerSymbol("AAPL"));
    assert(dispatcher.registerSymbol("MSFT"));
    assert(dispatcher.getWorkerCount() == 2);
    dispatcher.start();

    std::mutex mutex;
    std::condition_variable cv;
    std::vector<std::string> responses;

    auto callback = [&](const std::string& response) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            responses.push_back(response);
        }
        cv.notify_one();
    };

    dispatcher.submit(trading::MatchingRequest::newOrder(
        1, 10, 20001, "AAPL", trading::Side::Buy, 10000, 10, callback));
    dispatcher.submit(trading::MatchingRequest::newOrder(
        2, 11, 20002, "AAPL", trading::Side::Buy, 10001, 10, callback));
    dispatcher.submit(trading::MatchingRequest::queryOrderBook(3, "MSFT", 5, callback));
    dispatcher.submit(trading::MatchingRequest::queryOrderBook(4, "BAD", 5, callback));

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return responses.size() == 4; });
    }

    std::size_t first_aapl = responses.size();
    std::size_t second_aapl = responses.size();
    for (std::size_t i = 0; i < responses.size(); ++i) {
        if (contains(responses[i], "\"order_id\":20001")) {
            first_aapl = i;
        }
        if (contains(responses[i], "\"order_id\":20002")) {
            second_aapl = i;
        }
    }
    assert(first_aapl < second_aapl);
    bool saw_msft = false;
    bool saw_error = false;
    for (const auto& response : responses) {
        saw_msft = saw_msft || contains(response, "\"symbol\":\"MSFT\"");
        saw_error = saw_error || contains(response, "invalid symbol");
    }
    assert(saw_msft);
    assert(saw_error);
    dispatcher.stop();
    dispatcher.stop();

    std::cout << "test_matching_dispatcher passed\n";
    return 0;
}
