#include "storage/PersistenceWorker.h"

#include <sstream>

#include "utils/TimeUtil.h"

namespace trading::storage {

namespace {

const char* eventType(PersistenceEventType type) {
    switch (type) {
        case PersistenceEventType::Order:
            return "ORDER";
        case PersistenceEventType::Trade:
            return "TRADE";
        case PersistenceEventType::Cancel:
            return "CANCEL";
        case PersistenceEventType::Reject:
            return "REJECT";
    }
    return "UNKNOWN";
}

} // namespace

PersistenceWorker::PersistenceWorker(std::string mock_log_path)
    : mock_log_path_(std::move(mock_log_path)) {}

PersistenceWorker::~PersistenceWorker() {
    stop();
}

bool PersistenceWorker::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_) {
        return true;
    }

    if (mysql_pool_ == nullptr || !mysql_pool_->available()) {
        mock_stream_.open(mock_log_path_, std::ios::out | std::ios::app);
        if (!mock_stream_.is_open()) {
            return false;
        }
    }

    stopping_ = false;
    running_ = true;
    worker_ = std::thread(&PersistenceWorker::run, this);
    return true;
}

void PersistenceWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            if (mock_stream_.is_open()) {
                mock_stream_.flush();
                mock_stream_.close();
            }
            return;
        }
        stopping_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
    if (mock_stream_.is_open()) {
        mock_stream_.flush();
        mock_stream_.close();
    }
}

void PersistenceWorker::setMySQLPool(MySQLPool* mysql_pool) {
    std::lock_guard<std::mutex> lock(mutex_);
    mysql_pool_ = mysql_pool;
}

void PersistenceWorker::submitOrderEvent(const Order& order) {
    Event event;
    event.type = PersistenceEventType::Order;
    event.order = order;
    event.timestamp = nowMicros();
    submit(std::move(event));
}

void PersistenceWorker::submitTradeEvent(const Trade& trade) {
    Event event;
    event.type = PersistenceEventType::Trade;
    event.trade = trade;
    event.timestamp = nowMicros();
    submit(std::move(event));
}

void PersistenceWorker::submitCancelEvent(const Order& order) {
    Event event;
    event.type = PersistenceEventType::Cancel;
    event.order = order;
    event.timestamp = nowMicros();
    submit(std::move(event));
}

void PersistenceWorker::submitRejectEvent(const Order& order, const std::string& reason) {
    Event event;
    event.type = PersistenceEventType::Reject;
    event.order = order;
    event.reason = reason;
    event.timestamp = nowMicros();
    submit(std::move(event));
}

void PersistenceWorker::submit(Event event) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_ || stopping_) {
            return;
        }
        queue_.push(std::move(event));
    }
    cv_.notify_one();
}

void PersistenceWorker::run() {
    for (;;) {
        Event event;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty() && stopping_) {
                break;
            }
            event = std::move(queue_.front());
            queue_.pop();
        }
        handleEvent(event);
    }
}

void PersistenceWorker::handleEvent(const Event& event) {
    if (mysql_pool_ != nullptr && mysql_pool_->available()) {
        // Real SQL serialization will be plugged in when Connector/C++ is added.
        return;
    }
    writeMockEvent(event);
}

void PersistenceWorker::writeMockEvent(const Event& event) {
    if (!mock_stream_.is_open()) {
        return;
    }

    mock_stream_ << event.timestamp << " " << eventType(event.type);
    if (event.type == PersistenceEventType::Trade) {
        mock_stream_ << " trade_id=" << event.trade.trade_id
                     << " symbol=" << event.trade.symbol
                     << " buy_order_id=" << event.trade.buy_order_id
                     << " sell_order_id=" << event.trade.sell_order_id
                     << " price=" << event.trade.price
                     << " quantity=" << event.trade.quantity;
    } else {
        mock_stream_ << " order_id=" << event.order.order_id
                     << " user_id=" << event.order.user_id
                     << " symbol=" << event.order.symbol
                     << " side=" << toString(event.order.side)
                     << " price=" << event.order.price
                     << " quantity=" << event.order.quantity
                     << " remaining_quantity=" << event.order.remaining_quantity;
        if (!event.reason.empty()) {
            mock_stream_ << " reason=\"" << event.reason << "\"";
        }
    }
    mock_stream_ << '\n';
    mock_stream_.flush();
}

} // namespace trading::storage
