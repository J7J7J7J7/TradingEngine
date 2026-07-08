#include <cassert>
#include <iostream>
#include <vector>

#include "utils/OrderPool.h"

void testAllocateAndReuse() {
    trading::OrderPool pool(1);
    trading::Order* first = pool.allocate();
    assert(first != nullptr);
    first->order_id = 42;

    pool.deallocate(first);
    trading::Order* second = pool.allocate();
    assert(second == first);
    assert(second->order_id == 0);
    pool.deallocate(second);
}

void testManyAllocateRelease() {
    trading::OrderPool pool(8);
    std::vector<trading::Order*> orders;
    for (int i = 0; i < 1000; ++i) {
        trading::Order* order = pool.allocate();
        assert(order != nullptr);
        order->order_id = static_cast<trading::OrderId>(i + 1);
        orders.push_back(order);
    }
    for (trading::Order* order : orders) {
        pool.deallocate(order);
    }
    assert(pool.available() >= 1000);
}

int main() {
    testAllocateAndReuse();
    testManyAllocateRelease();
    std::cout << "test_order_pool passed\n";
    return 0;
}
