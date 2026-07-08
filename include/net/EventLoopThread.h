#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include "net/EventLoop.h"

namespace trading::net {

class EventLoopThread {
public:
    explicit EventLoopThread(PollerType poller_type = PollerType::Poll);
    ~EventLoopThread();

    EventLoopThread(const EventLoopThread&) = delete;
    EventLoopThread& operator=(const EventLoopThread&) = delete;

    EventLoop* startLoop();
    void stop();

private:
    void threadFunc();

    PollerType poller_type_{PollerType::Poll};
    std::unique_ptr<EventLoop> loop_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool started_{false};
};

} // namespace trading::net
