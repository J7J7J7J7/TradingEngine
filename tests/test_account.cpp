#include <cassert>
#include <iostream>

#include "engine/AccountManager.h"

namespace {

trading::Order makeOrder(
    trading::OrderId order_id,
    trading::UserId user_id,
    const std::string& symbol,
    trading::Side side,
    trading::Price price,
    trading::Quantity quantity) {
    return trading::Order{
        order_id,
        user_id,
        symbol,
        side,
        price,
        quantity,
        quantity,
        trading::OrderStatus::New,
        1
    };
}

void testDefaultCashAndBuyFreeze() {
    trading::AccountManager accounts;
    const trading::Account& account = accounts.getOrCreate(1);
    assert(account.cash_available == trading::AccountManager::kDefaultCash);
    assert(account.cash_frozen == 0);

    const auto buy = makeOrder(1, 1, "AAPL", trading::Side::Buy, 10000, 10);
    const auto result = accounts.freezeForOrder(buy);
    assert(result.success);

    const trading::Account* updated = accounts.find(1);
    assert(updated != nullptr);
    assert(updated->cash_available == trading::AccountManager::kDefaultCash - 100000);
    assert(updated->cash_frozen == 100000);
}

void testSellFreezeAndCancelRelease() {
    trading::AccountManager accounts;
    accounts.setPosition(2, "AAPL", 50);

    const auto sell = makeOrder(2, 2, "AAPL", trading::Side::Sell, 10000, 20);
    assert(accounts.freezeForOrder(sell).success);

    const trading::Account* seller = accounts.find(2);
    assert(seller != nullptr);
    assert(seller->positions.at("AAPL").available == 30);
    assert(seller->positions.at("AAPL").frozen == 20);

    trading::Order cancelled = sell;
    cancelled.remaining_quantity = 12;
    assert(accounts.releaseForCancel(cancelled).success);

    seller = accounts.find(2);
    assert(seller->positions.at("AAPL").available == 42);
    assert(seller->positions.at("AAPL").frozen == 8);
}

void testTradeSettlementAndBuyCancelRelease() {
    trading::AccountManager accounts;
    accounts.setPosition(20, "AAPL", 20);

    const auto buy = makeOrder(10, 10, "AAPL", trading::Side::Buy, 10100, 10);
    const auto sell = makeOrder(11, 20, "AAPL", trading::Side::Sell, 10000, 10);
    assert(accounts.freezeForOrder(buy).success);
    assert(accounts.freezeForOrder(sell).success);

    trading::Trade trade{1, buy.order_id, sell.order_id, "AAPL", 10000, 4, 1};
    accounts.applyTrade(trade, buy, sell);

    const trading::Account* buyer = accounts.find(10);
    const trading::Account* seller = accounts.find(20);
    assert(buyer != nullptr);
    assert(seller != nullptr);
    assert(buyer->positions.at("AAPL").available == 4);
    assert(buyer->cash_frozen == 60600);
    assert(buyer->cash_available == trading::AccountManager::kDefaultCash - 101000 + 400);
    assert(seller->positions.at("AAPL").frozen == 6);
    assert(seller->cash_available == trading::AccountManager::kDefaultCash + 40000);

    trading::Order remaining_buy = buy;
    remaining_buy.remaining_quantity = 6;
    assert(accounts.releaseForCancel(remaining_buy).success);
    buyer = accounts.find(10);
    assert(buyer->cash_frozen == 0);
}

} // namespace

int main() {
    testDefaultCashAndBuyFreeze();
    testSellFreezeAndCancelRelease();
    testTradeSettlementAndBuyCancelRelease();
    std::cout << "test_account passed\n";
    return 0;
}
