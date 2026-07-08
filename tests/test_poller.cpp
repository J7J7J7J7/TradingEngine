#include <cassert>
#include <iostream>
#include <unistd.h>

#include "net/EpollPoller.h"
#include "net/PollPoller.h"

void testPollPollerPipeReadable() {
    int fds[2]{-1, -1};
    assert(::pipe(fds) == 0);

    trading::net::PollPoller poller;
    assert(poller.add(fds[0], trading::net::kReadEvent));
    assert(poller.modify(fds[0], trading::net::kReadEvent | trading::net::kWriteEvent));
    assert(poller.modify(fds[0], trading::net::kReadEvent));

    const char byte = 'x';
    assert(::write(fds[1], &byte, 1) == 1);
    const auto active = poller.poll(1000);
    assert(!active.empty());
    assert(active[0].fd == fds[0]);
    assert((active[0].events & trading::net::kReadEvent) != 0);

    assert(poller.remove(fds[0]));
    ::close(fds[0]);
    ::close(fds[1]);
}

void testEpollPollerCompilesAndWorksWhenSupported() {
    trading::net::EpollPoller poller;
#ifdef __linux__
    int fds[2]{-1, -1};
    assert(::pipe(fds) == 0);
    assert(poller.supported());
    assert(poller.add(fds[0], trading::net::kReadEvent));
    const char byte = 'x';
    assert(::write(fds[1], &byte, 1) == 1);
    const auto active = poller.poll(1000);
    assert(!active.empty());
    assert(poller.remove(fds[0]));
    ::close(fds[0]);
    ::close(fds[1]);
#else
    assert(!poller.supported());
    assert(!poller.add(1, trading::net::kReadEvent));
#endif
}

int main() {
    testPollPollerPipeReadable();
    testEpollPollerCompilesAndWorksWhenSupported();
    std::cout << "test_poller passed\n";
    return 0;
}
