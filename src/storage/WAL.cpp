#include "storage/WAL.h"

#include <sstream>

namespace trading::storage {

namespace {

std::string escapeJson(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
            case '\\':
                escaped += "\\\\";
                break;
            case '"':
                escaped += "\\\"";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "\\t";
                break;
            default:
                escaped += ch;
                break;
        }
    }
    return escaped;
}

const char* eventType(WALEventType type) {
    switch (type) {
        case WALEventType::NewOrder:
            return "NEW_ORDER";
        case WALEventType::CancelOrder:
            return "CANCEL_ORDER";
        case WALEventType::Trade:
            return "TRADE";
        case WALEventType::OrderRejected:
            return "ORDER_REJECTED";
    }
    return "UNKNOWN";
}

std::string orderJson(WALEventType type, const Order& order, const std::string& reason = "") {
    std::ostringstream out;
    out << "{\"event_type\":\"" << eventType(type) << "\""
        << ",\"order_id\":" << order.order_id
        << ",\"user_id\":" << order.user_id
        << ",\"symbol\":\"" << escapeJson(order.symbol) << "\""
        << ",\"side\":\"" << toString(order.side) << "\""
        << ",\"price\":" << order.price
        << ",\"quantity\":" << order.quantity
        << ",\"remaining_quantity\":" << order.remaining_quantity
        << ",\"status\":\"" << toString(order.status) << "\""
        << ",\"timestamp\":" << order.created_at;
    if (!reason.empty()) {
        out << ",\"reason\":\"" << escapeJson(reason) << "\"";
    }
    out << "}";
    return out.str();
}

} // namespace

WAL::WAL(std::string path) {
    (void)open(path);
}

WAL::~WAL() {
    close();
}

WALResult WAL::open(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open()) {
        stream_.close();
    }

    path_ = path;
    stream_.open(path_, std::ios::out | std::ios::app);
    if (!stream_.is_open()) {
        return {false, "failed to open WAL file: " + path_};
    }
    return {true, "OK"};
}

WALResult WAL::appendNewOrder(const Order& order) {
    return appendLine(orderJson(WALEventType::NewOrder, order));
}

WALResult WAL::appendCancelOrder(const Order& order) {
    return appendLine(orderJson(WALEventType::CancelOrder, order));
}

WALResult WAL::appendTrade(const Trade& trade) {
    std::ostringstream out;
    out << "{\"event_type\":\"" << eventType(WALEventType::Trade) << "\""
        << ",\"order_id\":0"
        << ",\"user_id\":0"
        << ",\"symbol\":\"" << escapeJson(trade.symbol) << "\""
        << ",\"side\":\"\""
        << ",\"price\":" << trade.price
        << ",\"quantity\":" << trade.quantity
        << ",\"timestamp\":" << trade.created_at
        << ",\"payload\":{"
        << "\"trade_id\":" << trade.trade_id
        << ",\"buy_order_id\":" << trade.buy_order_id
        << ",\"sell_order_id\":" << trade.sell_order_id
        << "}}";
    return appendLine(out.str());
}

WALResult WAL::appendReject(const Order& order, const std::string& reason) {
    return appendLine(orderJson(WALEventType::OrderRejected, order, reason));
}

WALResult WAL::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!stream_.is_open()) {
        return {false, "WAL file is not open"};
    }
    stream_.flush();
    if (!stream_) {
        return {false, "failed to flush WAL file"};
    }
    return {true, "OK"};
}

void WAL::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
    }
}

std::vector<std::string> WAL::readAllEvents(const std::string& path) {
    std::ifstream input(path);
    std::vector<std::string> events;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty()) {
            events.push_back(line);
        }
    }
    return events;
}

WALResult WAL::replay() {
    return {true, "replay is reserved for a later phase"};
}

WALResult WAL::appendLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!stream_.is_open()) {
        return {false, "WAL file is not open"};
    }
    stream_ << line << '\n';
    if (!stream_) {
        return {false, "failed to append WAL event"};
    }
    return {true, "OK"};
}

} // namespace trading::storage
