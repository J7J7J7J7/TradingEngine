#pragma once

#include <cstdint>
#include <vector>

namespace trading::net {

enum PollEvent : std::uint32_t {
    kNoneEvent = 0,
    kReadEvent = 1U << 0U,
    kWriteEvent = 1U << 1U,
    kErrorEvent = 1U << 2U,
    kCloseEvent = 1U << 3U
};

struct ActiveEvent {
    int fd{-1};
    std::uint32_t events{kNoneEvent};
};

class Poller {
public:
    virtual ~Poller() = default;

    virtual bool add(int fd, std::uint32_t events) = 0;
    virtual bool modify(int fd, std::uint32_t events) = 0;
    virtual bool remove(int fd) = 0;
    virtual std::vector<ActiveEvent> poll(int timeout_ms) = 0;
};

enum class PollerType {
    Poll,
    Epoll
};

} // namespace trading::net
