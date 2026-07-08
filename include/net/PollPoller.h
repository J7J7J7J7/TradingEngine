#pragma once

#include <poll.h>

#include <unordered_map>
#include <vector>

#include "net/Poller.h"

namespace trading::net {

class PollPoller : public Poller {
public:
    bool add(int fd, std::uint32_t events) override;
    bool modify(int fd, std::uint32_t events) override;
    bool remove(int fd) override;
    std::vector<ActiveEvent> poll(int timeout_ms) override;

private:
    static short toPollEvents(std::uint32_t events);
    static std::uint32_t fromPollEvents(short events);

    std::vector<pollfd> fds_;
    std::unordered_map<int, std::size_t> index_;
};

} // namespace trading::net
