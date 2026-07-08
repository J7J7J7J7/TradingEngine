#include "net/EpollPoller.h"

#ifdef __linux__
#include <sys/epoll.h>
#include <unistd.h>
#endif

namespace trading::net {

#ifdef __linux__
namespace {

std::uint32_t fromEpollEvents(std::uint32_t events) {
    std::uint32_t result = kNoneEvent;
    if ((events & EPOLLIN) != 0) {
        result |= kReadEvent;
    }
    if ((events & EPOLLOUT) != 0) {
        result |= kWriteEvent;
    }
    if ((events & EPOLLERR) != 0) {
        result |= kErrorEvent;
    }
    if ((events & EPOLLHUP) != 0) {
        result |= kCloseEvent;
    }
    return result;
}

std::uint32_t toEpollEvents(std::uint32_t events) {
    std::uint32_t epoll_events = 0;
    if ((events & kReadEvent) != 0) {
        epoll_events |= EPOLLIN;
    }
    if ((events & kWriteEvent) != 0) {
        epoll_events |= EPOLLOUT;
    }
    return epoll_events;
}

} // namespace
#endif

EpollPoller::EpollPoller() {
#ifdef __linux__
    epoll_fd_ = ::epoll_create1(EPOLL_CLOEXEC);
#endif
}

EpollPoller::~EpollPoller() {
#ifdef __linux__
    if (epoll_fd_ >= 0) {
        ::close(epoll_fd_);
    }
#endif
}

bool EpollPoller::add(int fd, std::uint32_t events) {
#ifdef __linux__
    if (epoll_fd_ < 0) {
        return false;
    }
    epoll_event ev{};
    ev.events = toEpollEvents(events);
    ev.data.fd = fd;
    if (::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        return false;
    }
    fds_.insert(fd);
    return true;
#else
    (void)fd;
    (void)events;
    return false;
#endif
}

bool EpollPoller::modify(int fd, std::uint32_t events) {
#ifdef __linux__
    if (epoll_fd_ < 0 || fds_.find(fd) == fds_.end()) {
        return false;
    }
    epoll_event ev{};
    ev.events = toEpollEvents(events);
    ev.data.fd = fd;
    return ::epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, fd, &ev) == 0;
#else
    (void)fd;
    (void)events;
    return false;
#endif
}

bool EpollPoller::remove(int fd) {
#ifdef __linux__
    if (epoll_fd_ < 0) {
        return false;
    }
    fds_.erase(fd);
    return ::epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr) == 0;
#else
    (void)fd;
    return false;
#endif
}

std::vector<ActiveEvent> EpollPoller::poll(int timeout_ms) {
    std::vector<ActiveEvent> active;
#ifdef __linux__
    if (epoll_fd_ < 0) {
        return active;
    }
    std::vector<epoll_event> events(1024);
    const int ready = ::epoll_wait(epoll_fd_, events.data(), static_cast<int>(events.size()), timeout_ms);
    if (ready <= 0) {
        return active;
    }
    active.reserve(static_cast<std::size_t>(ready));
    for (int i = 0; i < ready; ++i) {
        active.push_back(ActiveEvent{events[i].data.fd, fromEpollEvents(events[i].events)});
    }
#else
    (void)timeout_ms;
#endif
    return active;
}

bool EpollPoller::supported() const {
#ifdef __linux__
    return epoll_fd_ >= 0;
#else
    return false;
#endif
}

} // namespace trading::net
