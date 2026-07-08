#include "utils/Metrics.h"

#include <chrono>
#include <iostream>

namespace trading {

Metrics::~Metrics() {
    stopReporter();
}

void Metrics::incrementActiveConnections() {
    active_connections_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::decrementActiveConnections() {
    std::uint64_t current = active_connections_.load(std::memory_order_relaxed);
    while (current > 0 &&
           !active_connections_.compare_exchange_weak(
               current, current - 1, std::memory_order_relaxed)) {
    }
}

void Metrics::incrementTotalConnections() {
    total_connections_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::incrementTotalMessages() {
    total_messages_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::incrementTotalOrders() {
    total_orders_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::incrementTotalCancels() {
    total_cancels_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::incrementTotalQueries() {
    total_queries_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::incrementTotalTrades(std::uint64_t count) {
    total_trades_.fetch_add(count, std::memory_order_relaxed);
}

void Metrics::incrementTotalErrors() {
    total_errors_.fetch_add(1, std::memory_order_relaxed);
}

MetricsSnapshot Metrics::snapshot() const {
    return MetricsSnapshot{
        active_connections_.load(std::memory_order_relaxed),
        total_connections_.load(std::memory_order_relaxed),
        total_messages_.load(std::memory_order_relaxed),
        total_orders_.load(std::memory_order_relaxed),
        total_cancels_.load(std::memory_order_relaxed),
        total_queries_.load(std::memory_order_relaxed),
        total_trades_.load(std::memory_order_relaxed),
        total_errors_.load(std::memory_order_relaxed)
    };
}

void Metrics::startReporter(int interval_seconds) {
    if (interval_seconds <= 0) {
        interval_seconds = 5;
    }
    bool expected = false;
    if (!reporter_running_.compare_exchange_strong(expected, true)) {
        return;
    }
    reporter_thread_ = std::thread(&Metrics::reporterLoop, this, interval_seconds);
}

void Metrics::stopReporter() {
    const bool was_running = reporter_running_.exchange(false);
    if (was_running && reporter_thread_.joinable()) {
        reporter_thread_.join();
    } else if (reporter_thread_.joinable()) {
        reporter_thread_.join();
    }
}

void Metrics::reporterLoop(int interval_seconds) {
    using namespace std::chrono_literals;
    const auto sleep_step = 100ms;
    int elapsed_ms = 0;
    const int interval_ms = interval_seconds * 1000;

    while (reporter_running_.load()) {
        std::this_thread::sleep_for(sleep_step);
        elapsed_ms += 100;
        if (elapsed_ms < interval_ms) {
            continue;
        }
        elapsed_ms = 0;
        const MetricsSnapshot s = snapshot();
        std::cout << "[metrics]"
                  << " active_connections=" << s.active_connections
                  << " total_connections=" << s.total_connections
                  << " total_messages=" << s.total_messages
                  << " total_orders=" << s.total_orders
                  << " total_cancels=" << s.total_cancels
                  << " total_queries=" << s.total_queries
                  << " total_trades=" << s.total_trades
                  << " total_errors=" << s.total_errors
                  << std::endl;
    }
}

} // namespace trading
