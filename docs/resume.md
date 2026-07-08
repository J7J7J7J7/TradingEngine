# TradingEngine Resume Notes

## 简洁版

- 基于 C++17 实现高并发交易撮合系统 TradingEngine，支持 WebSocket 下单、撤单、盘口查询和订阅，网络层采用主从 Reactor，支持 poll/epoll。
- 实现价格优先、时间优先限价单撮合，支持 AAPL/MSFT/TSLA/NVDA 多 symbol 订单簿、账户资金冻结、持仓冻结和成交结算。
- 设计 MatchingDispatcher/MatchingWorker 按 symbol 分队列模型，IO 线程只负责协议解析和请求投递，同一 symbol 保证顺序，不同 symbol 预留并行处理能力。
- 实现 WAL append-only 日志、AsyncLogger、PersistenceWorker、MySQL 表结构、OrderPool 和 Metrics 指标模块，增强可靠性与可观测性。
- 编写 asyncio WebSocket benchmark，分类统计业务拒单与真实系统错误；本机 macOS poll、4 IO threads、async matching workers 环境下，mixed + init_position 压测稳定完成 1000 连接、100000 请求，TPS 27080.48 req/s，P99 38.0985 ms，connection_errors 0，true_error_rate 0。

## 详细版

TradingEngine 是一个用于展示 C++ 高并发系统能力的交易撮合项目，使用 C++17 和 CMake 构建。系统核心包括自研 OrderBook、MatchingEngine、账户冻结/结算、WebSocket 服务端、主从 Reactor 网络层、WAL、异步日志、异步持久化和压测体系。

网络层实现了 WebSocket HTTP Upgrade 握手、SHA1 + Base64 的 Sec-WebSocket-Accept 生成、text frame 编码/解码、masked client frame 解码、close/ping/pong 基础处理。Reactor 层抽象 Poller 接口，macOS 默认使用 poll，Linux 支持 epoll；TcpServer 支持主 Reactor accept，新连接 round-robin 分发到 Sub Reactor 的多 IO 线程模型。

撮合层实现价格优先、时间优先的限价单撮合规则，每个 symbol 拥有独立订单簿。订单簿买盘按价格从高到低排序，卖盘按价格从低到高排序，同价按进入队列顺序处理。账户系统支持 cash_available、cash_frozen、position available/frozen，买单冻结资金，卖单冻结持仓，成交后更新买卖双方账户，撤单释放未成交部分冻结资产。

第七阶段引入 MatchingDispatcher/MatchingWorker：IO 线程将 new_order、cancel_order、query_orderbook 封装为 MatchingRequest 并投递到对应 symbol 的 worker 队列。worker 单线程 FIFO 处理请求，保证同一 symbol 顺序性。当前 MatchingEngine 仍含共享账户和订单索引，因此使用窄 mutex 保护共享状态；后续可通过账户分片、订单索引分片和 actor 化 MatchingEngine 释放更强并行能力。

工程可靠性方面，实现了 WAL JSON Lines append-only 日志，记录 NEW_ORDER、CANCEL_ORDER、TRADE、ORDER_REJECTED；实现 AsyncLogger 后台线程批量写日志；实现 PersistenceWorker 异步持久化队列，当前写入 mock log，并预留 MySQLPool 接口和 users/accounts/positions/orders/trades/event_logs 表结构。OrderPool 用于复用订单对象，减少频繁 new/delete 开销。

可观测性和压测方面，实现 Metrics 原子计数 active_connections、total_messages、orders、cancels、queries、trades、errors，服务端定期输出指标。benchmark/ws_benchmark.py 使用 Python asyncio + websockets 发起并发压测，输出 total_requests、success_requests、business_rejects、true_errors、TPS、average latency、P50/P95/P99、business_reject_rate、true_error_rate，并写入 latest_result.json 和 history_results.jsonl。本机 macOS poll、4 IO threads、async matching workers 环境下，buy-only 稳定链路完成 500 连接、50000 请求，TPS 30366.19 req/s，P99 18.0953 ms，business_reject_rate 0，true_error_rate 0；mixed + init_position 压测稳定完成 1000 连接、100000 请求，TPS 27080.48 req/s，平均延迟 31.5463 ms，P95 36.1685 ms，P99 38.0985 ms，connection_errors 0，true_error_rate 0。2000 连接开始出现连接建立失败，未写作稳定能力。

## English Version

- Built TradingEngine, a C++17 high-concurrency trading matching system with WebSocket APIs for order placement, cancellation, order book queries, and subscriptions.
- Implemented a master-sub Reactor networking layer with a pluggable Poller abstraction; macOS uses poll by default and Linux can use epoll.
- Designed a price-time-priority limit order book supporting multiple symbols such as AAPL, MSFT, TSLA, and NVDA, with independent order books per symbol.
- Implemented account risk checks, cash/position freezing, trade settlement, and cancellation release logic.
- Added MatchingDispatcher and MatchingWorker to decouple IO threads from matching execution; requests are routed into per-symbol FIFO queues to preserve ordering.
- Added WAL append-only logging, AsyncLogger, PersistenceWorker, MySQL schema design, OrderPool, and Metrics for reliability, persistence design, memory reuse, and observability.
- Built an asyncio WebSocket benchmark tool that separates business rejects from true system errors. In a local macOS poll setup with 4 IO threads and async matching workers, a mixed benchmark with preloaded benchmark positions completed 1,000 concurrent connections and 100,000 requests at 27,080.48 req/s, P99 latency of 38.0985 ms, zero connection errors, and true_error_rate of 0.
