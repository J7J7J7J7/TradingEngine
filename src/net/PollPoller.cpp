#include "net/PollPoller.h"

#include <algorithm>

namespace trading::net {

bool PollPoller::add(int fd, std::uint32_t events) {
    if (index_.find(fd) != index_.end()) {
        return modify(fd, events);
    }
    index_[fd] = fds_.size();
    fds_.push_back(pollfd{fd, toPollEvents(events), 0});
    return true;
}

bool PollPoller::modify(int fd, std::uint32_t events) {
    const auto it = index_.find(fd);
    if (it == index_.end()) {
        return false;
    }
    fds_[it->second].events = toPollEvents(events);
    fds_[it->second].revents = 0;
    return true;
}

bool PollPoller::remove(int fd) {
    const auto it = index_.find(fd);
    if (it == index_.end()) {
        return false;
    }
    const std::size_t pos = it->second;
    const std::size_t last = fds_.size() - 1;
    if (pos != last) {
        std::swap(fds_[pos], fds_[last]);
        index_[fds_[pos].fd] = pos;
    }
    fds_.pop_back();
    index_.erase(it);
    return true;
}

std::vector<ActiveEvent> PollPoller::poll(int timeout_ms) {
    std::vector<ActiveEvent> active;
    if (fds_.empty()) {
        return active;
    }

    const int ready = ::poll(fds_.data(), fds_.size(), timeout_ms);
    if (ready <= 0) {
        return active;
    }

    active.reserve(static_cast<std::size_t>(ready));
    for (const pollfd& fd : fds_) {
        if (fd.revents != 0) {
            active.push_back(ActiveEvent{fd.fd, fromPollEvents(fd.revents)});
        }
    }
    return active;
}

short PollPoller::toPollEvents(std::uint32_t events) {
    short poll_events = 0;
    if ((events & kReadEvent) != 0) {
        poll_events |= POLLIN;
    }
    if ((events & kWriteEvent) != 0) {
        poll_events |= POLLOUT;
    }
    return poll_events;
}

std::uint32_t PollPoller::fromPollEvents(short events) {
    std::uint32_t result = kNoneEvent;
    if ((events & POLLIN) != 0) {
        result |= kReadEvent;
    }
    if ((events & POLLOUT) != 0) {
        result |= kWriteEvent;
    }
    if ((events & (POLLERR | POLLNVAL)) != 0) {
        result |= kErrorEvent;
    }
    if ((events & POLLHUP) != 0) {
        result |= kCloseEvent;
    }
    return result;
}

} // namespace trading::net
