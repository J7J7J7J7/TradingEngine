#pragma once

#include <condition_variable>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "engine/MatchingEngine.h"
#include "engine/MatchingRequest.h"

namespace trading {

class MatchingWorker {
public:
    MatchingWorker(std::string symbol, MatchingEngine& engine, std::mutex& engine_mutex);
    ~MatchingWorker();

    MatchingWorker(const MatchingWorker&) = delete;
    MatchingWorker& operator=(const MatchingWorker&) = delete;

    void start();
    void stop();
    void submit(MatchingRequest request);
    const std::string& symbol() const { return symbol_; }

private:
    void run();
    void handle(MatchingRequest& request);
    std::string handleNewOrder(const MatchingRequest& request);
    std::string handleCancelOrder(const MatchingRequest& request);
    std::string handleQueryOrderBook(const MatchingRequest& request);

    std::string symbol_;
    MatchingEngine& engine_;
    std::mutex& engine_mutex_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<MatchingRequest> queue_;
    bool running_{false};
    bool stopping_{false};
};

} // namespace trading
