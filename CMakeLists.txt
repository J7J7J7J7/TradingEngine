cmake_minimum_required(VERSION 3.16)

project(TradingEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TRADINGENGINE_BUILD_TESTS "Build TradingEngine unit tests" ON)

find_package(Threads REQUIRED)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

add_library(trading_engine_core
    src/engine/OrderBook.cpp
    src/engine/AccountManager.cpp
    src/engine/MatchingEngine.cpp
    src/engine/MatchingDispatcher.cpp
    src/engine/MatchingRequest.cpp
    src/engine/MatchingWorker.cpp
    src/net/EventLoop.cpp
    src/net/EventLoopThread.cpp
    src/net/EventLoopThreadPool.cpp
    src/net/EpollPoller.cpp
    src/net/MessageRouter.cpp
    src/net/PollPoller.cpp
    src/net/TcpConnection.cpp
    src/net/TcpServer.cpp
    src/net/WebSocket.cpp
    src/storage/MySQLPool.cpp
    src/storage/PersistenceWorker.cpp
    src/storage/WAL.cpp
    src/utils/AsyncLogger.cpp
    src/utils/Metrics.cpp
    src/utils/OrderPool.cpp
    src/utils/TimeUtil.cpp
)

target_include_directories(trading_engine_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(trading_engine_core PUBLIC Threads::Threads)

target_compile_options(trading_engine_core PRIVATE
    $<$<CXX_COMPILER_ID:AppleClang,Clang,GNU>:-Wall -Wextra -Wpedantic>
)

add_executable(trading_engine src/main.cpp)
target_link_libraries(trading_engine PRIVATE trading_engine_core)

if(TRADINGENGINE_BUILD_TESTS)
    enable_testing()

    add_executable(test_orderbook tests/test_orderbook.cpp)
    target_link_libraries(test_orderbook PRIVATE trading_engine_core)
    add_test(NAME orderbook COMMAND test_orderbook)

    add_executable(test_matching tests/test_matching.cpp)
    target_link_libraries(test_matching PRIVATE trading_engine_core)
    add_test(NAME matching COMMAND test_matching)

    add_executable(test_account tests/test_account.cpp)
    target_link_libraries(test_account PRIVATE trading_engine_core)
    add_test(NAME account COMMAND test_account)

    add_executable(test_matching_engine tests/test_matching_engine.cpp)
    target_link_libraries(test_matching_engine PRIVATE trading_engine_core)
    add_test(NAME matching_engine COMMAND test_matching_engine)

    add_executable(test_order_pool tests/test_order_pool.cpp)
    target_link_libraries(test_order_pool PRIVATE trading_engine_core)
    add_test(NAME order_pool COMMAND test_order_pool)

    add_executable(test_wal tests/test_wal.cpp)
    target_link_libraries(test_wal PRIVATE trading_engine_core)
    add_test(NAME wal COMMAND test_wal)

    add_executable(test_async_logger tests/test_async_logger.cpp)
    target_link_libraries(test_async_logger PRIVATE trading_engine_core)
    add_test(NAME async_logger COMMAND test_async_logger)

    add_executable(test_persistence_worker tests/test_persistence_worker.cpp)
    target_link_libraries(test_persistence_worker PRIVATE trading_engine_core)
    add_test(NAME persistence_worker COMMAND test_persistence_worker)

    add_executable(test_websocket tests/test_websocket.cpp)
    target_link_libraries(test_websocket PRIVATE trading_engine_core)
    add_test(NAME websocket COMMAND test_websocket)

    add_executable(test_message_router tests/test_message_router.cpp)
    target_link_libraries(test_message_router PRIVATE trading_engine_core)
    add_test(NAME message_router COMMAND test_message_router)

    add_executable(test_metrics tests/test_metrics.cpp)
    target_link_libraries(test_metrics PRIVATE trading_engine_core)
    add_test(NAME metrics COMMAND test_metrics)

    add_executable(test_poller tests/test_poller.cpp)
    target_link_libraries(test_poller PRIVATE trading_engine_core)
    add_test(NAME poller COMMAND test_poller)

    add_executable(test_event_loop_thread_pool tests/test_event_loop_thread_pool.cpp)
    target_link_libraries(test_event_loop_thread_pool PRIVATE trading_engine_core)
    add_test(NAME event_loop_thread_pool COMMAND test_event_loop_thread_pool)

    add_executable(test_matching_worker tests/test_matching_worker.cpp)
    target_link_libraries(test_matching_worker PRIVATE trading_engine_core)
    add_test(NAME matching_worker COMMAND test_matching_worker)

    add_executable(test_matching_dispatcher tests/test_matching_dispatcher.cpp)
    target_link_libraries(test_matching_dispatcher PRIVATE trading_engine_core)
    add_test(NAME matching_dispatcher COMMAND test_matching_dispatcher)

    add_executable(test_message_router_async tests/test_message_router_async.cpp)
    target_link_libraries(test_message_router_async PRIVATE trading_engine_core)
    add_test(NAME message_router_async COMMAND test_message_router_async)
endif()
