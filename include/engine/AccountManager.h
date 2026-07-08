#pragma once

#include <string>
#include <unordered_map>

#include "engine/Order.h"

namespace trading {

struct Position {
    std::string symbol;
    Quantity available{0};
    Quantity frozen{0};
};

struct Account {
    UserId user_id{0};
    Price cash_available{10000000}; // 100,000 USD in cents
    Price cash_frozen{0};
    std::unordered_map<std::string, Position> positions;
};

struct AccountOperationResult {
    bool success{false};
    std::string message;
};

class AccountManager {
public:
    static constexpr Price kDefaultCash = 10000000;

    Account& getOrCreate(UserId user_id);
    const Account* find(UserId user_id) const;
    void setPosition(UserId user_id, const std::string& symbol, Quantity quantity);

    AccountOperationResult canPlaceOrder(const Order& order) const;
    AccountOperationResult freezeForOrder(const Order& order);
    AccountOperationResult releaseForCancel(const Order& order);
    void applyTrade(const Trade& trade, const Order& buy_order, const Order& sell_order);

private:
    std::unordered_map<UserId, Account> accounts_;
};

} // namespace trading
