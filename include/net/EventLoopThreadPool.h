#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "net/EventLoopThread.h"

namespace trading::net {

class EventLoopThreadPool {
public:
    EventLoopThreadPool(std::size_t io_thread_count, PollerType poller_type = PollerType::Poll);
    ~EventLoopThreadPool();

    EventLoopThreadPool(const EventLoopThreadPool&) = delete;
    EventLoopThreadPool& operator=(const EventLoopThreadPool&) = delete;

    void start();
    EventLoop* getNextLoop();
    void stop();
    std::size_t size() const { return loops_.size(); }

private:
    std::size_t io_thread_count_{0};
    PollerType poller_type_{PollerType::Poll};
    std::vector<std::unique_ptr<EventLoopThread>> threads_;
    std::vector<EventLoop*> loops_;
    std::size_t next_{0};
};

} // namespace trading::net
