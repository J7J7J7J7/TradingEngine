#pragma once

#include <cstddef>

namespace trading {

class ThreadPool {
public:
    explicit ThreadPool(std::size_t thread_count) : thread_count_(thread_count) {}
    std::size_t threadCount() const { return thread_count_; }

private:
    std::size_t thread_count_{0};
};

} // namespace trading
