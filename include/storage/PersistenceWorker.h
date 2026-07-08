#pragma once

#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "engine/Order.h"
#include "storage/MySQLPool.h"

namespace trading::storage {

enum class PersistenceEventType {
    Order,
    Trade,
    Cancel,
    Reject
};

class PersistenceWorker {
public:
    explicit PersistenceWorker(std::string mock_log_path = "persistence_mock.log");
    ~PersistenceWorker();

    PersistenceWorker(const PersistenceWorker&) = delete;
    PersistenceWorker& operator=(const PersistenceWorker&) = delete;

    bool start();
    void stop();

    void setMySQLPool(MySQLPool* mysql_pool);
    void submitOrderEvent(const Order& order);
    void submitTradeEvent(const Trade& trade);
    void submitCancelEvent(const Order& order);
    void submitRejectEvent(const Order& order, const std::string& reason);

private:
    struct Event {
        PersistenceEventType type{PersistenceEventType::Order};
        Order order;
        Trade trade;
        std::string reason;
        std::int64_t timestamp{0};
    };

    void submit(Event event);
    void run();
    void handleEvent(const Event& event);
    void writeMockEvent(const Event& event);

    std::string mock_log_path_;
    std::ofstream mock_stream_;
    MySQLPool* mysql_pool_{nullptr};
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<Event> queue_;
    bool running_{false};
    bool stopping_{false};
};

} // namespace trading::storage
