#include "engine/MatchingDispatcher.h"

#include <utility>

namespace trading {

namespace {

std::string errorJson(const std::string& message) {
    return "{\"type\":\"error\",\"success\":false,\"error_code\":\"INVALID_SYMBOL\",\"message\":\"" + message + "\"}";
}

} // namespace

MatchingDispatcher::MatchingDispatcher(MatchingEngine& engine) : engine_(engine) {}

MatchingDispatcher::~MatchingDispatcher() {
    stop();
}

bool MatchingDispatcher::registerSymbol(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (workers_.find(symbol) != workers_.end()) {
        return false;
    }
    engine_.registerSymbol(symbol);
    auto worker = std::make_unique<MatchingWorker>(symbol, engine_, engine_mutex_);
    if (started_) {
        worker->start();
    }
    workers_[symbol] = std::move(worker);
    return true;
}

void MatchingDispatcher::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
        return;
    }
    started_ = true;
    for (auto& [_, worker] : workers_) {
        worker->start();
    }
}

void MatchingDispatcher::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [_, worker] : workers_) {
        worker->stop();
    }
    started_ = false;
}

void MatchingDispatcher::submit(MatchingRequest request) {
    MatchingWorker* worker = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = workers_.find(request.symbol);
        if (it != workers_.end()) {
            worker = it->second.get();
        }
    }

    if (worker == nullptr) {
        if (request.callback) {
            request.callback(errorJson("invalid symbol"));
        }
        return;
    }
    worker->submit(std::move(request));
}

std::string MatchingDispatcher::runExclusive(const std::function<std::string()>& fn) {
    std::lock_guard<std::mutex> lock(engine_mutex_);
    return fn();
}

std::size_t MatchingDispatcher::getWorkerCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return workers_.size();
}

bool MatchingDispatcher::hasSymbol(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return workers_.find(symbol) != workers_.end();
}

} // namespace trading
