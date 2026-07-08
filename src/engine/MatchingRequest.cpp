#include "engine/MatchingRequest.h"

#include <utility>

namespace trading {

MatchingRequest MatchingRequest::newOrder(
    std::uint64_t request_id,
    UserId user_id,
    OrderId order_id,
    std::string symbol,
    Side side,
    Price price,
    Quantity quantity,
    Callback callback) {
    MatchingRequest request;
    request.request_id = request_id;
    request.type = MatchingRequestType::NewOrder;
    request.user_id = user_id;
    request.order_id = order_id;
    request.symbol = std::move(symbol);
    request.side = side;
    request.price = price;
    request.quantity = quantity;
    request.callback = std::move(callback);
    return request;
}

MatchingRequest MatchingRequest::cancelOrder(
    std::uint64_t request_id,
    UserId user_id,
    OrderId order_id,
    std::string symbol,
    Callback callback) {
    MatchingRequest request;
    request.request_id = request_id;
    request.type = MatchingRequestType::CancelOrder;
    request.user_id = user_id;
    request.order_id = order_id;
    request.symbol = std::move(symbol);
    request.callback = std::move(callback);
    return request;
}

MatchingRequest MatchingRequest::queryOrderBook(
    std::uint64_t request_id,
    std::string symbol,
    std::size_t depth,
    Callback callback) {
    MatchingRequest request;
    request.request_id = request_id;
    request.type = MatchingRequestType::QueryOrderBook;
    request.symbol = std::move(symbol);
    request.depth = depth;
    request.callback = std::move(callback);
    return request;
}

} // namespace trading
