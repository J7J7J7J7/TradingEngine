#include "engine/MatchingWorker.h"

#include <optional>
#include <sstream>
#include <utility>

namespace trading {

namespace {

std::string priceToJson(Price price) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    out << static_cast<double>(price) / 100.0;
    return out.str();
}

std::string tradesJson(const std::vector<Trade>& trades) {
    std::ostringstream out;
    out << "[";
    for (std::size_t i = 0; i < trades.size(); ++i) {
        if (i > 0) {
            out << ",";
        }
        out << "{\"trade_id\":" << trades[i].trade_id
            << ",\"price\":" << priceToJson(trades[i].price)
            << ",\"quantity\":" << trades[i].quantity
            << "}";
    }
    out << "]";
    return out.str();
}

std::string levelsJson(const std::vector<PriceLevel>& levels) {
    std::ostringstream out;
    out << "[";
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (i > 0) {
            out << ",";
        }
        out << "{\"price\":" << priceToJson(levels[i].price)
            << ",\"quantity\":" << levels[i].quantity
            << "}";
    }
    out << "]";
    return out.str();
}

std::string errorJson(const std::string& message) {
    return "{\"type\":\"error\",\"success\":false,\"error_code\":\"ENGINE_ERROR\",\"message\":\"" + message + "\"}";
}

std::string errorJson(const std::string& code, const std::string& message) {
    return "{\"type\":\"error\",\"success\":false,\"error_code\":\"" + code +
           "\",\"message\":\"" + message + "\"}";
}

std::string errorCodeFromEngineStatus(EngineStatus status, const std::string& message) {
    switch (status) {
        case EngineStatus::InvalidSymbol:
            return "INVALID_SYMBOL";
        case EngineStatus::InvalidOrder:
            return "ENGINE_ERROR";
        case EngineStatus::OrderNotFound:
            if (message.find("no cancellable") != std::string::npos) {
                return "CANCEL_REJECTED";
            }
            return "ORDER_NOT_FOUND";
        case EngineStatus::InsufficientCash:
            return "INSUFFICIENT_CASH";
        case EngineStatus::InsufficientPosition:
            return "INSUFFICIENT_POSITION";
        case EngineStatus::AccountError:
            return "ENGINE_ERROR";
        case EngineStatus::Ok:
            return "";
    }
    return "ENGINE_ERROR";
}

} // namespace

MatchingWorker::MatchingWorker(std::string symbol, MatchingEngine& engine, std::mutex& engine_mutex)
    : symbol_(std::move(symbol)), engine_(engine), engine_mutex_(engine_mutex) {}

MatchingWorker::~MatchingWorker() {
    stop();
}

void MatchingWorker::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_) {
        return;
    }
    stopping_ = false;
    running_ = true;
    thread_ = std::thread(&MatchingWorker::run, this);
}

void MatchingWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            return;
        }
        stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
}

void MatchingWorker::submit(MatchingRequest request) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) {
            if (request.callback) {
                request.callback(errorJson("matching worker stopped"));
            }
            return;
        }
        queue_.push(std::move(request));
    }
    cv_.notify_one();
}

void MatchingWorker::run() {
    for (;;) {
        MatchingRequest request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty() && stopping_) {
                break;
            }
            request = std::move(queue_.front());
            queue_.pop();
        }
        handle(request);
    }
}

void MatchingWorker::handle(MatchingRequest& request) {
    std::string response;
    switch (request.type) {
        case MatchingRequestType::NewOrder:
            response = handleNewOrder(request);
            break;
        case MatchingRequestType::CancelOrder:
            response = handleCancelOrder(request);
            break;
        case MatchingRequestType::QueryOrderBook:
            response = handleQueryOrderBook(request);
            break;
        default:
            response = errorJson("unsupported matching request");
            break;
    }
    if (request.callback) {
        request.callback(response);
    }
}

std::string MatchingWorker::handleNewOrder(const MatchingRequest& request) {
    Order order;
    order.order_id = request.order_id;
    order.user_id = request.user_id;
    order.symbol = request.symbol;
    order.side = request.side;
    order.price = request.price;
    order.quantity = request.quantity;
    order.remaining_quantity = request.quantity;

    SubmitOrderResult result;
    {
        // Current MatchingEngine has shared account/order indexes; serialize access until they are sharded.
        std::lock_guard<std::mutex> lock(engine_mutex_);
        result = engine_.submitOrder(order);
    }

    std::ostringstream out;
    out << "{\"type\":\"order_result\""
        << ",\"success\":" << (result.ok() ? "true" : "false")
        << (result.ok() ? "" : ",\"error_code\":\"" + errorCodeFromEngineStatus(result.status, result.message) + "\"")
        << ",\"order_id\":" << result.order.order_id
        << ",\"status\":\"" << toString(result.order.status) << "\""
        << ",\"message\":\"" << result.message << "\""
        << ",\"trades\":" << tradesJson(result.trades)
        << "}";
    return out.str();
}

std::string MatchingWorker::handleCancelOrder(const MatchingRequest& request) {
    CancelOrderResult result;
    {
        std::lock_guard<std::mutex> lock(engine_mutex_);
        result = engine_.cancelOrder(request.order_id);
    }
    const OrderStatus status = result.order.has_value()
        ? result.order->status
        : OrderStatus::Rejected;

    std::ostringstream out;
    out << "{\"type\":\"cancel_result\""
        << ",\"success\":" << (result.ok() ? "true" : "false")
        << (result.ok() ? "" : ",\"error_code\":\"" + errorCodeFromEngineStatus(result.status, result.message) + "\"")
        << ",\"order_id\":" << request.order_id
        << ",\"status\":\"" << toString(status) << "\""
        << ",\"message\":\"" << result.message << "\""
        << "}";
    return out.str();
}

std::string MatchingWorker::handleQueryOrderBook(const MatchingRequest& request) {
    std::optional<OrderBookSnapshot> snapshot;
    {
        std::lock_guard<std::mutex> lock(engine_mutex_);
        snapshot = engine_.getOrderBookSnapshot(request.symbol, request.depth);
    }
    if (!snapshot.has_value()) {
        return errorJson("INVALID_SYMBOL", "invalid symbol");
    }

    std::ostringstream out;
    out << "{\"type\":\"orderbook_snapshot\""
        << ",\"symbol\":\"" << snapshot->symbol << "\""
        << ",\"bids\":" << levelsJson(snapshot->bids)
        << ",\"asks\":" << levelsJson(snapshot->asks)
        << "}";
    return out.str();
}

} // namespace trading
