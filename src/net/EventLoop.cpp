#include "net/EventLoop.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <utility>

#include "net/EpollPoller.h"
#include "net/PollPoller.h"

namespace trading::net {

namespace {

bool setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

} // namespace

EventLoop::EventLoop(PollerType poller_type) {
    createPoller(poller_type);
    setupWakeup();
}

EventLoop::~EventLoop() {
    quit();
    if (wakeup_read_fd_ >= 0) {
        poller_->remove(wakeup_read_fd_);
        ::close(wakeup_read_fd_);
    }
    if (wakeup_write_fd_ >= 0) {
        ::close(wakeup_write_fd_);
    }
}

void EventLoop::add(int fd, Callback readable, Callback writable) {
    addConnection(fd, std::move(readable), std::move(writable));
}

void EventLoop::addConnection(int fd, Callback readable, Callback writable) {
    entries_[fd] = Entry{std::move(readable), std::move(writable), kReadEvent};
    poller_->add(fd, kReadEvent);
}

void EventLoop::updateConnection(int fd, bool want_write) {
    const auto it = entries_.find(fd);
    if (it == entries_.end()) {
        return;
    }
    it->second.events = kReadEvent | (want_write ? kWriteEvent : kNoneEvent);
    poller_->modify(fd, it->second.events);
}

void EventLoop::remove(int fd) {
    removeConnection(fd);
}

void EventLoop::removeConnection(int fd) {
    poller_->remove(fd);
    entries_.erase(fd);
}

void EventLoop::loop(int timeout_ms) {
    running_ = true;
    while (running_) {
        const auto active = poller_->poll(timeout_ms);
        for (const ActiveEvent& event : active) {
            if (event.fd == wakeup_read_fd_) {
                handleWakeup();
                continue;
            }
            const auto it = entries_.find(event.fd);
            if (it == entries_.end()) {
                continue;
            }
            if ((event.events & (kErrorEvent | kCloseEvent)) != 0) {
                if (it->second.readable) {
                    it->second.readable(event.fd);
                }
                continue;
            }
            if ((event.events & kReadEvent) != 0 && it->second.readable) {
                it->second.readable(event.fd);
            }
            if ((event.events & kWriteEvent) != 0 && it->second.writable) {
                it->second.writable(event.fd);
            }
        }
        doPendingFunctors();
    }
    doPendingFunctors();
}

void EventLoop::quit() {
    running_ = false;
    wakeup();
}

void EventLoop::runInLoop(Functor functor) {
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        pending_functors_.push(std::move(functor));
    }
    wakeup();
}

void EventLoop::createPoller(PollerType poller_type) {
    if (poller_type == PollerType::Epoll) {
        auto epoll = std::make_unique<EpollPoller>();
        if (epoll->supported()) {
            poller_ = std::move(epoll);
            return;
        }
    }
    poller_ = std::make_unique<PollPoller>();
}

void EventLoop::setupWakeup() {
    int fds[2]{-1, -1};
    if (::pipe(fds) != 0) {
        return;
    }
    wakeup_read_fd_ = fds[0];
    wakeup_write_fd_ = fds[1];
    (void)setNonBlocking(wakeup_read_fd_);
    (void)setNonBlocking(wakeup_write_fd_);
    poller_->add(wakeup_read_fd_, kReadEvent);
}

void EventLoop::wakeup() {
    if (wakeup_write_fd_ < 0) {
        return;
    }
    const std::uint8_t byte = 1;
    (void)::write(wakeup_write_fd_, &byte, sizeof(byte));
}

void EventLoop::handleWakeup() {
    if (wakeup_read_fd_ < 0) {
        return;
    }
    std::array<char, 64> buffer{};
    while (::read(wakeup_read_fd_, buffer.data(), buffer.size()) > 0) {
    }
}

void EventLoop::doPendingFunctors() {
    std::queue<Functor> local;
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        std::swap(local, pending_functors_);
    }
    while (!local.empty()) {
        local.front()();
        local.pop();
    }
}

} // namespace trading::net
