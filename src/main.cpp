#include <iostream>
#include <string>

#include "engine/MatchingEngine.h"
#include "engine/OrderBook.h"
#include "engine/MatchingDispatcher.h"
#include "net/TcpServer.h"
#include "storage/PersistenceWorker.h"
#include "storage/WAL.h"
#include "utils/Metrics.h"

namespace {

struct ServerOptions {
    std::size_t io_threads{0};
    trading::net::PollerType poller_type{trading::net::PollerType::Poll};
    bool matching_workers{true};
};

int runDemo() {
    trading::OrderBook book("AAPL");

    trading::Order sell{
        1, 101, "AAPL", trading::Side::Sell, 10000, 10, 10,
        trading::OrderStatus::New, 1
    };
    trading::Order buy{
        2, 102, "AAPL", trading::Side::Buy, 10100, 5, 5,
        trading::OrderStatus::New, 2
    };

    book.addOrder(sell);
    auto result = book.addOrder(buy);

    std::cout << "TradingEngine demo: trades=" << result.trades.size()
              << ", best_bid_levels=" << book.topBids(5).size()
              << ", best_ask_levels=" << book.topAsks(5).size() << '\n';
    return 0;
}

ServerOptions parseOptions(int argc, char** argv) {
    ServerOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--io-threads" && i + 1 < argc) {
            options.io_threads = static_cast<std::size_t>(std::stoul(argv[++i]));
        } else if (arg == "--poller" && i + 1 < argc) {
            const std::string value = argv[++i];
            if (value == "epoll") {
#ifdef __linux__
                options.poller_type = trading::net::PollerType::Epoll;
#else
                std::cout << "epoll only supported on Linux, fallback to poll" << std::endl;
                options.poller_type = trading::net::PollerType::Poll;
#endif
            } else {
                options.poller_type = trading::net::PollerType::Poll;
            }
        } else if (arg == "--matching-workers" && i + 1 < argc) {
            const std::string value = argv[++i];
            options.matching_workers = value != "off";
        }
    }
    return options;
}

int runServer(const ServerOptions& options) {
    trading::MatchingEngine engine;

    trading::storage::WAL wal;
    (void)wal.open("trading_engine.wal.jsonl");
    trading::storage::PersistenceWorker persistence("persistence_mock.log");
    (void)persistence.start();

    engine.setWAL(&wal);
    engine.setPersistenceWorker(&persistence);

    trading::MatchingDispatcher dispatcher(engine);
    if (options.matching_workers) {
        dispatcher.registerSymbol("AAPL");
        dispatcher.registerSymbol("MSFT");
        dispatcher.registerSymbol("TSLA");
        dispatcher.registerSymbol("NVDA");
        dispatcher.start();
    }

    trading::Metrics metrics;
    metrics.startReporter(5);

    trading::net::TcpServer server(
        "127.0.0.1",
        9000,
        engine,
        &metrics,
        options.matching_workers ? &dispatcher : nullptr,
        options.io_threads,
        options.poller_type);
    std::cout << "TradingEngine server listening on 127.0.0.1:9000" << std::endl;
    const bool ok = server.start();

    metrics.stopReporter();
    dispatcher.stop();
    persistence.stop();
    wal.close();
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--demo") {
        return runDemo();
    }
    return runServer(parseOptions(argc, argv));
}
