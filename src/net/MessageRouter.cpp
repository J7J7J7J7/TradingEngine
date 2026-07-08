#include "net/MessageRouter.h"

#include <cmath>
#include <sstream>

#include "net/TcpConnection.h"

namespace trading::net {

namespace {

std::string getStringField(const std::string& json, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    const auto key_pos = json.find(pattern);
    if (key_pos == std::string::npos) {
        return "";
    }
    const auto colon = json.find(':', key_pos + pattern.size());
    if (colon == std::string::npos) {
        return "";
    }
    const auto first_quote = json.find('"', colon + 1);
    if (first_quote == std::string::npos) {
        return "";
    }
    const auto second_quote = json.find('"', first_quote + 1);
    if (second_quote == std::string::npos) {
        return "";
    }
    return json.substr(first_quote + 1, second_quote - first_quote - 1);
}

double getNumberField(const std::string& json, const std::string& key, double default_value = 0.0) {
    const std::string pattern = "\"" + key + "\"";
    const auto key_pos = json.find(pattern);
    if (key_pos == std::string::npos) {
        return default_value;
    }
    const auto colon = json.find(':', key_pos + pattern.size());
    if (colon == std::string::npos) {
        return default_value;
    }
    const auto start = json.find_first_of("-0123456789", colon + 1);
    if (start == std::string::npos) {
        return default_value;
    }
    const auto end = json.find_first_not_of("0123456789.-", start);
    try {
        return std::stod(json.substr(start, end - start));
    } catch (...) {
        return default_value;
    }
}

Price dollarsToCents(double price) {
    return static_cast<Price>(std::llround(price * 100.0));
}

std::string priceToJson(Price price) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    out << static_cast<double>(price) / 100.0;
    return out.str();
}

std::string statusToJson(OrderStatus status) {
    return toString(status);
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

std::string errorJson(const std::string& code, const std::string& message) {
    return "{\"type\":\"error\",\"success\":false,\"error_code\":\"" + code +
           "\",\"message\":\"" + message + "\"}";
}

std::string initPositionJson(
    bool success,
    UserId user_id,
    const std::string& symbol,
    Quantity quantity,
    const std::string& error_code,
    const std::string& message) {
    std::ostringstream out;
    out << "{\"type\":\"init_position_result\""
        << ",\"success\":" << (success ? "true" : "false")
        << ",\"user_id\":" << user_id
        << ",\"symbol\":\"" << symbol << "\""
        << ",\"quantity\":" << quantity
        << ",\"error_code\":\"" << error_code << "\""
        << ",\"message\":\"" << message << "\""
        << "}";
    return out.str();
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

MessageRouter::MessageRouter(MatchingEngine& engine, Metrics* metrics)
    : engine_(engine), metrics_(metrics) {}

MessageRouter::MessageRouter(MatchingEngine& engine, MatchingDispatcher* dispatcher, Metrics* metrics)
    : engine_(engine), dispatcher_(dispatcher), metrics_(metrics) {}

std::string MessageRouter::route(const std::string& message, TcpConnection* connection) {
    const std::string type = getStringField(message, "type");
    if (type == "new_order") {
        return handleNewOrder(message);
    }
    if (type == "cancel_order") {
        return handleCancelOrder(message);
    }
    if (type == "query_orderbook") {
        return handleQueryOrderBook(message);
    }
    if (type == "subscribe_orderbook") {
        return handleSubscribeOrderBook(message, connection);
    }
    if (type == "init_position") {
        return handleInitPosition(message);
    }
    if (metrics_ != nullptr) {
        metrics_->incrementTotalErrors();
    }
    return errorJson("UNKNOWN_TYPE", "unknown message type");
}

bool MessageRouter::routeAsync(const std::string& message, SendCallback send, TcpConnection* connection) {
    if (dispatcher_ == nullptr) {
        send(route(message, connection));
        return false;
    }

    const std::string type = getStringField(message, "type");
    if (type == "new_order") {
        if (metrics_ != nullptr) {
            metrics_->incrementTotalOrders();
        }
        const OrderId order_id = next_order_id_.fetch_add(1);
        const std::string symbol = getStringField(message, "symbol");
        {
            std::lock_guard<std::mutex> lock(order_symbols_mutex_);
            async_order_symbols_[order_id] = symbol;
        }
        const std::string side_text = getStringField(message, "side");
        MatchingRequest request = MatchingRequest::newOrder(
            next_request_id_.fetch_add(1),
            static_cast<UserId>(getNumberField(message, "user_id")),
            order_id,
            symbol,
            side_text == "SELL" ? Side::Sell : Side::Buy,
            dollarsToCents(getNumberField(message, "price")),
            static_cast<Quantity>(getNumberField(message, "quantity")),
            std::move(send));
        dispatcher_->submit(std::move(request));
        return true;
    }
    if (type == "cancel_order") {
        if (metrics_ != nullptr) {
            metrics_->incrementTotalCancels();
        }
        const auto order_id = static_cast<OrderId>(getNumberField(message, "order_id"));
        std::string symbol = getStringField(message, "symbol");
        if (symbol.empty()) {
            std::lock_guard<std::mutex> lock(order_symbols_mutex_);
            const auto it = async_order_symbols_.find(order_id);
            if (it != async_order_symbols_.end()) {
                symbol = it->second;
            }
        }
        MatchingRequest request = MatchingRequest::cancelOrder(
            next_request_id_.fetch_add(1),
            static_cast<UserId>(getNumberField(message, "user_id")),
            order_id,
            symbol,
            std::move(send));
        dispatcher_->submit(std::move(request));
        return true;
    }
    if (type == "query_orderbook") {
        if (metrics_ != nullptr) {
            metrics_->incrementTotalQueries();
        }
        MatchingRequest request = MatchingRequest::queryOrderBook(
            next_request_id_.fetch_add(1),
            getStringField(message, "symbol"),
            static_cast<std::size_t>(getNumberField(message, "depth", 5.0)),
            std::move(send));
        dispatcher_->submit(std::move(request));
        return true;
    }
    if (type == "subscribe_orderbook") {
        send(handleSubscribeOrderBook(message, connection));
        return false;
    }
    if (type == "init_position") {
        if (dispatcher_ != nullptr) {
            send(dispatcher_->runExclusive([&] { return handleInitPosition(message); }));
        } else {
            send(handleInitPosition(message));
        }
        return false;
    }
    if (metrics_ != nullptr) {
        metrics_->incrementTotalErrors();
    }
    send(errorJson("UNKNOWN_TYPE", "unknown message type"));
    return false;
}

std::string MessageRouter::handleNewOrder(const std::string& message) {
    if (metrics_ != nullptr) {
        metrics_->incrementTotalOrders();
    }
    const auto user_id = static_cast<UserId>(getNumberField(message, "user_id"));
    const std::string symbol = getStringField(message, "symbol");
    const std::string side_text = getStringField(message, "side");
    const Price price = dollarsToCents(getNumberField(message, "price"));
    const auto quantity = static_cast<Quantity>(getNumberField(message, "quantity"));
    const Side side = side_text == "SELL" ? Side::Sell : Side::Buy;

    Order order;
    order.order_id = next_order_id_.fetch_add(1);
    order.user_id = user_id;
    order.symbol = symbol;
    order.side = side;
    order.price = price;
    order.quantity = quantity;
    order.remaining_quantity = quantity;

    SubmitOrderResult result = engine_.submitOrder(order);
    if (metrics_ != nullptr) {
        metrics_->incrementTotalTrades(result.trades.size());
        if (!result.ok()) {
            metrics_->incrementTotalErrors();
        }
    }
    std::ostringstream out;
    out << "{\"type\":\"order_result\""
        << ",\"success\":" << (result.ok() ? "true" : "false")
        << (result.ok() ? "" : ",\"error_code\":\"" + errorCodeFromEngineStatus(result.status, result.message) + "\"")
        << ",\"order_id\":" << result.order.order_id
        << ",\"status\":\"" << statusToJson(result.order.status) << "\""
        << ",\"message\":\"" << result.message << "\""
        << ",\"trades\":" << tradesJson(result.trades)
        << "}";
    return out.str();
}

std::string MessageRouter::handleCancelOrder(const std::string& message) {
    if (metrics_ != nullptr) {
        metrics_->incrementTotalCancels();
    }
    const auto order_id = static_cast<OrderId>(getNumberField(message, "order_id"));
    CancelOrderResult result = engine_.cancelOrder(order_id);
    if (metrics_ != nullptr && !result.ok()) {
        metrics_->incrementTotalErrors();
    }
    const OrderStatus status = result.order.has_value()
        ? result.order->status
        : OrderStatus::Rejected;
    std::ostringstream out;
    out << "{\"type\":\"cancel_result\""
        << ",\"success\":" << (result.ok() ? "true" : "false")
        << (result.ok() ? "" : ",\"error_code\":\"" + errorCodeFromEngineStatus(result.status, result.message) + "\"")
        << ",\"order_id\":" << order_id
        << ",\"status\":\"" << statusToJson(status) << "\""
        << ",\"message\":\"" << result.message << "\""
        << "}";
    return out.str();
}

std::string MessageRouter::handleQueryOrderBook(const std::string& message) {
    if (metrics_ != nullptr) {
        metrics_->incrementTotalQueries();
    }
    const std::string symbol = getStringField(message, "symbol");
    const auto depth = static_cast<std::size_t>(getNumberField(message, "depth", 5.0));
    const auto snapshot = engine_.getOrderBookSnapshot(symbol, depth);
    if (!snapshot.has_value()) {
        if (metrics_ != nullptr) {
            metrics_->incrementTotalErrors();
        }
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

std::string MessageRouter::handleSubscribeOrderBook(const std::string& message, TcpConnection* connection) {
    const std::string symbol = getStringField(message, "symbol");
    if (!engine_.getOrderBookSnapshot(symbol, 1).has_value()) {
        if (metrics_ != nullptr) {
            metrics_->incrementTotalErrors();
        }
        return "{\"type\":\"subscribe_result\",\"success\":false,\"error_code\":\"INVALID_SYMBOL\",\"symbol\":\"" + symbol +
               "\",\"message\":\"invalid symbol\"}";
    }
    if (connection != nullptr) {
        connection->subscribe(symbol);
    }
    return "{\"type\":\"subscribe_result\",\"success\":true,\"symbol\":\"" + symbol + "\"}";
}

std::string MessageRouter::handleInitPosition(const std::string& message) {
    const auto user_id = static_cast<UserId>(getNumberField(message, "user_id"));
    const std::string symbol = getStringField(message, "symbol");
    const auto quantity = static_cast<Quantity>(getNumberField(message, "quantity"));

    if (!engine_.getOrderBookSnapshot(symbol, 1).has_value()) {
        return initPositionJson(false, user_id, symbol, quantity, "INVALID_SYMBOL", "invalid symbol");
    }
    if (quantity <= 0) {
        return initPositionJson(false, user_id, symbol, quantity, "INVALID_QUANTITY", "quantity must be positive");
    }

    engine_.accounts().setPosition(user_id, symbol, quantity);
    return initPositionJson(true, user_id, symbol, quantity, "", "OK");
}

} // namespace trading::net
