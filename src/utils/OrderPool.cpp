#include "utils/OrderPool.h"

namespace trading {

OrderPool::OrderPool(std::size_t preallocate_count) {
    storage_.reserve(preallocate_count);
    free_list_.reserve(preallocate_count);
    for (std::size_t i = 0; i < preallocate_count; ++i) {
        auto order = std::make_unique<Order>();
        free_list_.push_back(order.get());
        storage_.push_back(std::move(order));
    }
}

OrderPool::~OrderPool() = default;

Order* OrderPool::allocate() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (free_list_.empty()) {
        auto order = std::make_unique<Order>();
        Order* raw = order.get();
        storage_.push_back(std::move(order));
        return raw;
    }

    Order* order = free_list_.back();
    free_list_.pop_back();
    return order;
}

void OrderPool::deallocate(Order* order) {
    if (order == nullptr) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    *order = Order{};
    free_list_.push_back(order);
}

std::size_t OrderPool::available() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return free_list_.size();
}

} // namespace trading
