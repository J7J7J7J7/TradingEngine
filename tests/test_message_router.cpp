#include <cassert>
#include <iostream>
#include <string>

#include "engine/MatchingEngine.h"
#include "net/MessageRouter.h"

namespace {

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

} // namespace

int main() {
    trading::MatchingEngine engine;
    trading::net::MessageRouter router(engine);

    const std::string init_position =
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"AAPL\",\"quantity\":10000}";
    const std::string init_position_response = router.route(init_position);
    assert(contains(init_position_response, "\"type\":\"init_position_result\""));
    assert(contains(init_position_response, "\"success\":true"));
    assert(contains(init_position_response, "\"error_code\":\"\""));

    const std::string sell_order =
        "{\"type\":\"new_order\",\"user_id\":2,\"symbol\":\"AAPL\","
        "\"side\":\"SELL\",\"price\":181.0,\"quantity\":100}";
    const std::string sell_order_response = router.route(sell_order);
    assert(contains(sell_order_response, "\"type\":\"order_result\""));
    assert(contains(sell_order_response, "\"success\":true"));

    const std::string bad_init_symbol =
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"META\",\"quantity\":10000}";
    const std::string bad_init_symbol_response = router.route(bad_init_symbol);
    assert(contains(bad_init_symbol_response, "\"success\":false"));
    assert(contains(bad_init_symbol_response, "\"error_code\":\"INVALID_SYMBOL\""));

    const std::string bad_init_quantity =
        "{\"type\":\"init_position\",\"user_id\":2,\"symbol\":\"AAPL\",\"quantity\":0}";
    const std::string bad_init_quantity_response = router.route(bad_init_quantity);
    assert(contains(bad_init_quantity_response, "\"success\":false"));
    assert(contains(bad_init_quantity_response, "\"error_code\":\"INVALID_QUANTITY\""));

    const std::string new_order =
        "{\"type\":\"new_order\",\"user_id\":1,\"symbol\":\"AAPL\","
        "\"side\":\"BUY\",\"price\":180.5,\"quantity\":100}";
    const std::string new_order_response = router.route(new_order);
    assert(contains(new_order_response, "\"type\":\"order_result\""));
    assert(contains(new_order_response, "\"success\":true"));
    assert(contains(new_order_response, "\"order_id\":10002"));

    const std::string query =
        "{\"type\":\"query_orderbook\",\"symbol\":\"AAPL\",\"depth\":5}";
    const std::string query_response = router.route(query);
    assert(contains(query_response, "\"type\":\"orderbook_snapshot\""));
    assert(contains(query_response, "\"bids\""));
    assert(contains(query_response, "180.50"));

    const std::string cancel =
        "{\"type\":\"cancel_order\",\"user_id\":1,\"order_id\":10002}";
    const std::string cancel_response = router.route(cancel);
    assert(contains(cancel_response, "\"type\":\"cancel_result\""));
    assert(contains(cancel_response, "\"success\":true"));
    assert(contains(cancel_response, "CANCELLED"));

    const std::string unknown = router.route("{\"type\":\"not_supported\"}");
    assert(contains(unknown, "\"type\":\"error\""));
    assert(contains(unknown, "unknown message type"));

    const std::string bad_symbol =
        "{\"type\":\"new_order\",\"user_id\":1,\"symbol\":\"META\","
        "\"side\":\"BUY\",\"price\":1.0,\"quantity\":1}";
    const std::string bad_symbol_response = router.route(bad_symbol);
    assert(contains(bad_symbol_response, "\"success\":false"));
    assert(contains(bad_symbol_response, "invalid symbol"));

    std::cout << "test_message_router passed\n";
    return 0;
}
