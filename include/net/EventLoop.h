#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <unordered_map>

#include "net/Poller.h"

namespace trading::net {

class EventLoop {
public:
    using Callback = std::function<void(int)>;
    using Functor = std::function<void()>;

    explicit EventLoop(PollerType poller_type = PollerType::Poll);
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    void add(int fd, Callback readable, Callback writable = {});
    void addConnection(int fd, Callback readable, Callback writable = {});
    void updateConnection(int fd, bool want_write);
    void remove(int fd);
    void removeConnection(int fd);
    void loop(int timeout_ms = 1000);
    void quit();
    void stop() { quit(); }
    void runInLoop(Functor functor);

private:
    struct Entry {
        Callback readable;
        Callback writable;
        std::uint32_t events{kReadEvent};
    };

    void createPoller(PollerType poller_type);
    void setupWakeup();
    void wakeup();
    void handleWakeup();
    void doPendingFunctors();

    std::atomic<bool> running_{false};
    std::unique_ptr<Poller> poller_;
    std::unordered_map<int, Entry> entries_;
    std::mutex pending_mutex_;
    std::queue<Functor> pending_functors_;
    int wakeup_read_fd_{-1};
    int wakeup_write_fd_{-1};
};

} // namespace trading::net
