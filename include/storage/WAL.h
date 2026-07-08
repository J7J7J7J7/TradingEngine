#pragma once

#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "engine/Order.h"

namespace trading::storage {

enum class WALEventType {
    NewOrder,
    CancelOrder,
    Trade,
    OrderRejected
};

struct WALResult {
    bool success{false};
    std::string message;
};

class WAL {
public:
    WAL() = default;
    explicit WAL(std::string path);
    ~WAL();

    WAL(const WAL&) = delete;
    WAL& operator=(const WAL&) = delete;

    WALResult open(const std::string& path);
    WALResult appendNewOrder(const Order& order);
    WALResult appendCancelOrder(const Order& order);
    WALResult appendTrade(const Trade& trade);
    WALResult appendReject(const Order& order, const std::string& reason);
    WALResult flush();
    void close();

    static std::vector<std::string> readAllEvents(const std::string& path);

    // Placeholder for phase-four recovery: parse WAL events and rebuild engine state.
    WALResult replay();

    const std::string& path() const { return path_; }

private:
    WALResult appendLine(const std::string& line);

    std::string path_;
    std::ofstream stream_;
    mutable std::mutex mutex_;
};

} // namespace trading::storage
