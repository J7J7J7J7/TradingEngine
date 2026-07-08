#include <cassert>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

#include "engine/MatchingWorker.h"

namespace {

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

} // namespace

int main() {
    trading::MatchingEngine engine;
    std::mutex engine_mutex;
    trading::MatchingWorker worker("AAPL", engine, engine_mutex);
    worker.start();

    std::mutex mutex;
    std::condition_variable cv;
    std::vector<std::string> responses;

    for (int i = 0; i < 3; ++i) {
        worker.submit(trading::MatchingRequest::newOrder(
            static_cast<std::uint64_t>(i + 1),
            100,
            static_cast<trading::OrderId>(10001 + i),
            "AAPL",
            trading::Side::Buy,
            10000 + i,
            10,
            [&](const std::string& response) {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    responses.push_back(response);
                }
                cv.notify_one();
            }));
    }

    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return responses.size() == 3; });
    }

    assert(contains(responses[0], "\"order_id\":10001"));
    assert(contains(responses[1], "\"order_id\":10002"));
    assert(contains(responses[2], "\"order_id\":10003"));
    worker.stop();
    worker.stop();

    std::cout << "test_matching_worker passed\n";
    return 0;
}
