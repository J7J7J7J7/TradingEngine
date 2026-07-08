#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

namespace trading {

struct MetricsSnapshot {
    std::uint64_t active_connections{0};
    std::uint64_t total_connections{0};
    std::uint64_t total_messages{0};
    std::uint64_t total_orders{0};
    std::uint64_t total_cancels{0};
    std::uint64_t total_queries{0};
    std::uint64_t total_trades{0};
    std::uint64_t total_errors{0};
};

class Metrics {
public:
    Metrics() = default;
    ~Metrics();

    Metrics(const Metrics&) = delete;
    Metrics& operator=(const Metrics&) = delete;

    void incrementActiveConnections();
    void decrementActiveConnections();
    void incrementTotalConnections();
    void incrementTotalMessages();
    void incrementTotalOrders();
    void incrementTotalCancels();
    void incrementTotalQueries();
    void incrementTotalTrades(std::uint64_t count = 1);
    void incrementTotalErrors();

    MetricsSnapshot snapshot() const;
    void startReporter(int interval_seconds);
    void stopReporter();

private:
    void reporterLoop(int interval_seconds);

    std::atomic<std::uint64_t> active_connections_{0};
    std::atomic<std::uint64_t> total_connections_{0};
    std::atomic<std::uint64_t> total_messages_{0};
    std::atomic<std::uint64_t> total_orders_{0};
    std::atomic<std::uint64_t> total_cancels_{0};
    std::atomic<std::uint64_t> total_queries_{0};
    std::atomic<std::uint64_t> total_trades_{0};
    std::atomic<std::uint64_t> total_errors_{0};

    std::atomic<bool> reporter_running_{false};
    std::thread reporter_thread_;
};

} // namespace trading
