#include <cassert>
#include <iostream>

#include "net/EventLoopThreadPool.h"

void testRoundRobinLoops() {
    trading::net::EventLoopThreadPool pool(2, trading::net::PollerType::Poll);
    pool.start();
    assert(pool.size() == 2);
    trading::net::EventLoop* first = pool.getNextLoop();
    trading::net::EventLoop* second = pool.getNextLoop();
    trading::net::EventLoop* third = pool.getNextLoop();
    assert(first != nullptr);
    assert(second != nullptr);
    assert(first != second);
    assert(third == first);
    pool.stop();
}

void testZeroThreadFallback() {
    trading::net::EventLoopThreadPool pool(0, trading::net::PollerType::Poll);
    pool.start();
    assert(pool.size() == 0);
    assert(pool.getNextLoop() == nullptr);
    pool.stop();
}

int main() {
    testRoundRobinLoops();
    testZeroThreadFallback();
    std::cout << "test_event_loop_thread_pool passed\n";
    return 0;
}
