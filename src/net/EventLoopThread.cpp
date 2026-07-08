#include "net/EventLoopThread.h"

namespace trading::net {

EventLoopThread::EventLoopThread(PollerType poller_type) : poller_type_(poller_type) {}

EventLoopThread::~EventLoopThread() {
    stop();
}

EventLoop* EventLoopThread::startLoop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (started_) {
            return loop_.get();
        }
        started_ = true;
    }

    thread_ = std::thread(&EventLoopThread::threadFunc, this);

    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return loop_ != nullptr; });
    return loop_.get();
}

void EventLoopThread::stop() {
    EventLoop* loop = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        loop = loop_.get();
    }
    if (loop != nullptr) {
        loop->quit();
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

void EventLoopThread::threadFunc() {
    auto loop = std::make_unique<EventLoop>(poller_type_);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        loop_ = std::move(loop);
    }
    cv_.notify_one();
    loop_->loop();
}

} // namespace trading::net
