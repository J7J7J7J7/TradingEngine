#pragma once

#include <unordered_set>
#include <vector>

#include "net/Poller.h"

namespace trading::net {

class EpollPoller : public Poller {
public:
    EpollPoller();
    ~EpollPoller() override;

    EpollPoller(const EpollPoller&) = delete;
    EpollPoller& operator=(const EpollPoller&) = delete;

    bool add(int fd, std::uint32_t events) override;
    bool modify(int fd, std::uint32_t events) override;
    bool remove(int fd) override;
    std::vector<ActiveEvent> poll(int timeout_ms) override;
    bool supported() const;

private:
    [[maybe_unused]] int epoll_fd_{-1};
    std::unordered_set<int> fds_;
};

} // namespace trading::net
