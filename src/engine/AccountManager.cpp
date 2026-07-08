#include "engine/AccountManager.h"

#include <algorithm>

namespace trading {

Account& AccountManager::getOrCreate(UserId user_id) {
    auto [it, inserted] = accounts_.try_emplace(user_id);
    if (inserted) {
        it->second.user_id = user_id;
        it->second.cash_available = kDefaultCash;
    }
    return it->second;
}

const Account* AccountManager::find(UserId user_id) const {
    const auto it = accounts_.find(user_id);
    if (it == accounts_.end()) {
        return nullptr;
    }
    return &it->second;
}

void AccountManager::setPosition(UserId user_id, const std::string& symbol, Quantity quantity) {
    Account& account = getOrCreate(user_id);
    Position& position = account.positions[symbol];
    position.symbol = symbol;
    position.available = quantity;
}

AccountOperationResult AccountManager::canPlaceOrder(const Order& order) const {
    const auto account_it = accounts_.find(order.user_id);
    if (account_it == accounts_.end()) {
        if (order.side == Side::Buy) {
            const Price required_cash = order.price * order.quantity;
            return required_cash <= kDefaultCash
                ? AccountOperationResult{true, "OK"}
                : AccountOperationResult{false, "insufficient cash"};
        }
        return {false, "insufficient position"};
    }

    const Account& account = account_it->second;
    if (order.side == Side::Buy) {
        const Price required_cash = order.price * order.quantity;
        return account.cash_available >= required_cash
            ? AccountOperationResult{true, "OK"}
            : AccountOperationResult{false, "insufficient cash"};
    }

    const auto position_it = account.positions.find(order.symbol);
    if (position_it == account.positions.end()) {
        return {false, "insufficient position"};
    }
    const Position& position = position_it->second;
    return position.available >= order.quantity
        ? AccountOperationResult{true, "OK"}
        : AccountOperationResult{false, "insufficient position"};
}

AccountOperationResult AccountManager::freezeForOrder(const Order& order) {
    AccountOperationResult check = canPlaceOrder(order);
    if (!check.success) {
        return check;
    }

    Account& account = getOrCreate(order.user_id);
    if (order.side == Side::Buy) {
        const Price required_cash = order.price * order.quantity;
        account.cash_available -= required_cash;
        account.cash_frozen += required_cash;
        return {true, "OK"};
    }

    Position& position = account.positions[order.symbol];
    position.symbol = order.symbol;
    position.available -= order.quantity;
    position.frozen += order.quantity;
    return {true, "OK"};
}

AccountOperationResult AccountManager::releaseForCancel(const Order& order) {
    Account& account = getOrCreate(order.user_id);
    if (order.side == Side::Buy) {
        const Price release_cash = order.price * order.remaining_quantity;
        if (account.cash_frozen < release_cash) {
            return {false, "frozen cash would become negative"};
        }
        account.cash_frozen -= release_cash;
        account.cash_available += release_cash;
        return {true, "OK"};
    }

    Position& position = account.positions[order.symbol];
    position.symbol = order.symbol;
    if (position.frozen < order.remaining_quantity) {
        return {false, "frozen position would become negative"};
    }
    position.frozen -= order.remaining_quantity;
    position.available += order.remaining_quantity;
    return {true, "OK"};
}

void AccountManager::applyTrade(const Trade& trade, const Order& buy_order, const Order& sell_order) {
    Account& buyer = getOrCreate(buy_order.user_id);
    Account& seller = getOrCreate(sell_order.user_id);

    const Price notional = trade.price * trade.quantity;
    const Price reserved_at_limit = buy_order.price * trade.quantity;

    buyer.cash_frozen = std::max<Price>(0, buyer.cash_frozen - reserved_at_limit);
    buyer.cash_available += reserved_at_limit - notional;
    Position& buyer_position = buyer.positions[trade.symbol];
    buyer_position.symbol = trade.symbol;
    buyer_position.available += trade.quantity;

    Position& seller_position = seller.positions[trade.symbol];
    seller_position.symbol = trade.symbol;
    seller_position.frozen = std::max<Quantity>(0, seller_position.frozen - trade.quantity);
    seller.cash_available += notional;
}

} // namespace trading
