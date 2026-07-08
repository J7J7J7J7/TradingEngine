#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "engine/MatchingWorker.h"

namespace trading {

class MatchingDispatcher {
public:
    explicit MatchingDispatcher(MatchingEngine& engine);
    ~MatchingDispatcher();

    MatchingDispatcher(const MatchingDispatcher&) = delete;
    MatchingDispatcher& operator=(const MatchingDispatcher&) = delete;

    bool registerSymbol(const std::string& symbol);
    void start();
    void stop();
    void submit(MatchingRequest request);
    std::string runExclusive(const std::function<std::string()>& fn);
    std::size_t getWorkerCount() const;
    bool hasSymbol(const std::string& symbol) const;

private:
    MatchingEngine& engine_;
    mutable std::mutex mutex_;
    std::mutex engine_mutex_;
    std::unordered_map<std::string, std::unique_ptr<MatchingWorker>> workers_;
    bool started_{false};
};

} // namespace trading
