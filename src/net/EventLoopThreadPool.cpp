#include "net/EventLoopThreadPool.h"

namespace trading::net {

EventLoopThreadPool::EventLoopThreadPool(std::size_t io_thread_count, PollerType poller_type)
    : io_thread_count_(io_thread_count), poller_type_(poller_type) {}

EventLoopThreadPool::~EventLoopThreadPool() {
    stop();
}

void EventLoopThreadPool::start() {
    if (!threads_.empty() || io_thread_count_ == 0) {
        return;
    }
    threads_.reserve(io_thread_count_);
    loops_.reserve(io_thread_count_);
    for (std::size_t i = 0; i < io_thread_count_; ++i) {
        auto thread = std::make_unique<EventLoopThread>(poller_type_);
        EventLoop* loop = thread->startLoop();
        loops_.push_back(loop);
        threads_.push_back(std::move(thread));
    }
}

EventLoop* EventLoopThreadPool::getNextLoop() {
    if (loops_.empty()) {
        return nullptr;
    }
    EventLoop* loop = loops_[next_];
    next_ = (next_ + 1) % loops_.size();
    return loop;
}

void EventLoopThreadPool::stop() {
    for (auto& thread : threads_) {
        thread->stop();
    }
    loops_.clear();
    threads_.clear();
    next_ = 0;
}

} // namespace trading::net
