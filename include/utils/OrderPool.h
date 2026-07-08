#pragma once

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

#include "engine/Order.h"

namespace trading {

class OrderPool {
public:
    explicit OrderPool(std::size_t preallocate_count = 100000);
    ~OrderPool();

    OrderPool(const OrderPool&) = delete;
    OrderPool& operator=(const OrderPool&) = delete;

    Order* allocate();
    void deallocate(Order* order);
    std::size_t available() const;

private:
    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Order>> storage_;
    std::vector<Order*> free_list_;
};

} // namespace trading
