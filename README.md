# C++ 高性能交易系统

TradingEngine 是一个基于 C++17 的交易系统 / 撮合引擎原型项目，重点展示高并发 WebSocket 请求接入、订单路由、撮合任务分发、限价单撮合、错误归因和压测统计能力。

项目定位是简历和系统设计展示用 prototype，不是生产级交易所系统。本文中的能力描述均基于当前源码实现；压测数据来自本机环境，不代表线上部署能力。

## 项目简介

TradingEngine 模拟交易系统中的核心请求链路：客户端通过 WebSocket 发送下单、撤单、盘口查询等请求，服务端完成协议解析、消息路由、按 symbol 分发撮合任务、账户冻结与结算、订单簿撮合，并返回结构化 JSON response 和 `error_code`。

项目不仅实现交易主链路，也实现了压测与失败归因工具：压测脚本会区分业务拒单和系统错误，记录 TPS、P95/P99 延迟、连接错误、超时错误、`business_reject_rate` 和 `true_error_rate`，用于判断系统稳定性和瓶颈位置。

## 系统架构

```mermaid
flowchart TD
    A["Benchmark / WebSocket Client"] --> B["TcpServer"]
    B --> C["WebSocketCodec<br/>Upgrade / Frame Decode"]
    C --> D["EventLoop / Poller<br/>poll or Linux epoll"]
    D --> E["MessageRouter"]
    E --> F{"matching-workers enabled?"}
    F -->|"off"| G["MatchingEngine<br/>sync path"]
    F -->|"on"| H["MatchingDispatcher"]
    H --> I["MatchingWorker<br/>per symbol FIFO queue"]
    I --> G
    G --> J["OrderBook<br/>price-time priority"]
    G --> K["AccountManager<br/>cash / position freeze"]
    G --> L["WAL / PersistenceWorker"]
    G --> M["JSON Response<br/>success / error_code"]
    M --> B
```

架构说明：

- 网络接入层负责 TCP accept、WebSocket 握手、frame 解码和响应写回；连接 fd 由事件循环监听读写事件，避免每个连接阻塞一个线程。
- `MessageRouter` 位于协议层和撮合层之间，只负责识别消息类型、抽取字段、构造撮合请求和生成 JSON response。
- 异步模式下，`MatchingDispatcher` 根据请求中的 `symbol` 查找对应 `MatchingWorker`，同一 symbol 的请求进入同一 FIFO 队列，保证同一交易对的处理顺序。
- `MatchingWorker` 是后台线程，循环从队列取出 `MatchingRequest` 并调用 `MatchingEngine`。当前 `MatchingEngine` 仍有共享账户、订单索引和持久化状态，因此 worker 调用 engine 时使用共享 mutex 保护一致性；这是当前 prototype 的明确限制，也是后续优化方向。
- `MatchingEngine` 负责订单校验、账户冻结、订单簿撮合、成交结算、订单状态维护、WAL 和异步持久化事件投递。

这套架构适合高并发交易请求处理的原因在于：网络 I/O 与撮合逻辑解耦，连接处理由 Reactor/Poller 驱动，撮合请求以任务形式进入 worker 队列；同一 symbol 保序，不同 symbol 具备进一步并行化的架构基础。

## 核心技术实现

### 网络接入层

网络层由 `TcpServer`、`TcpConnection`、`EventLoop`、`Poller` 和 `WebSocketCodec` 组成。

`TcpServer` 创建非阻塞 listen socket，绑定 `127.0.0.1:9000`，使用 `SOMAXCONN` listen backlog。单线程模式下主循环直接通过 `poll` 同时监听 listen fd 和连接 fd；多 IO 线程模式下，主线程负责 accept，新连接通过 `EventLoopThreadPool::getNextLoop()` round-robin 分发到 Sub Reactor。

每个 `EventLoop` 内部持有一个 `Poller`，事件类型抽象为 READ、WRITE、ERROR、CLOSE。`PollPoller` 基于 `poll(2)` 维护 fd 列表；Linux 下 `EpollPoller` 使用 `epoll_create1`、`epoll_ctl` 和 `epoll_wait` 监听连接 fd 的读写、错误和关闭事件。macOS 环境不支持 epoll，代码会 fallback 到 poll，本机压测结果也来自 poll。

跨线程任务投递通过 `EventLoop::runInLoop()` 完成：任务进入 `pending_functors_` 队列后，EventLoop 通过 pipe wakeup 唤醒 poller，并在事件循环中执行 pending functor。这用于把新连接注册到 Sub Reactor，也用于异步撮合完成后把响应投递回连接所属的 EventLoop。

`WebSocketCodec` 实现了 HTTP Upgrade 判断、`Sec-WebSocket-Key` 提取、SHA1 + Base64 生成 `Sec-WebSocket-Accept`、text frame 编码、masked client frame 解码、ping/pong/close 基础处理。`TcpConnection` 持有 read buffer、write buffer、订阅 symbol 集合和所属 EventLoop，响应写入 write buffer 后通过 WRITE 事件 flush 回客户端。

### 消息路由层

`MessageRouter` 是 WebSocket 文本消息进入撮合系统的入口。当前实现通过轻量字符串解析函数提取 JSON 字段，例如 `type`、`symbol`、`user_id`、`price`、`quantity`，没有引入完整 JSON parser。

支持的消息类型包括：

- `new_order`
- `cancel_order`
- `query_orderbook`
- `subscribe_orderbook`
- `init_position`，仅用于 benchmark/dev 初始化持仓

同步模式下，`route()` 直接调用 `handleNewOrder()`、`handleCancelOrder()` 等处理函数并返回 JSON 字符串。异步模式下，`routeAsync()` 将 `new_order`、`cancel_order`、`query_orderbook` 封装成 `MatchingRequest`，携带 callback 后提交给 `MatchingDispatcher`。撮合完成后 callback 调用 `TcpServer::sendTextToConnection()`，响应会被投递回连接所属 EventLoop 写出。

非法请求和业务拒单都会返回结构化 response。典型失败 response 包含：

```json
{
  "success": false,
  "error_code": "INSUFFICIENT_POSITION",
  "message": "insufficient position"
}
```

`error_code` 是压测脚本做失败归因的基础：服务端把撮合状态映射为 `INVALID_SYMBOL`、`INSUFFICIENT_CASH`、`INSUFFICIENT_POSITION`、`ORDER_NOT_FOUND`、`CANCEL_REJECTED`、`ENGINE_ERROR` 等错误码，客户端据此判断这是业务拒单还是系统错误。

### 撮合分发层

`MatchingDispatcher` 维护 `symbol -> MatchingWorker` 的映射。服务启动时为 AAPL、MSFT、TSLA、NVDA 注册 worker；提交请求时，dispatcher 根据 `MatchingRequest.symbol` 查找 worker 并调用 `worker->submit()`。

这个设计的作用是把同一交易对的请求固定投递到同一 worker 队列，避免多个 worker 同时操作同一个 symbol 的订单簿，从设计上保证同一 symbol 的请求顺序。当前版本仍使用共享 `engine_mutex_` 保护整个 `MatchingEngine`，因此还没有完全释放多 symbol 并行撮合能力；但请求分发边界已经按 symbol 建好，后续可通过账户分片、订单索引分片、按 symbol 拆分 engine 状态进一步减少共享锁。

`MatchingDispatcher::runExclusive()` 用于 `init_position` 这类管理请求在异步模式下复用同一把 engine mutex，避免 benchmark 初始化持仓与撮合 worker 同时修改账户状态。

### 撮合工作线程

`MatchingWorker` 每个实例拥有：

- 一个后台 `std::thread`
- 一个 `std::queue<MatchingRequest>`
- 一个 `std::mutex`
- 一个 `std::condition_variable`
- 一个 worker 绑定的 `symbol`

`submit()` 将请求 push 到队列并 `notify_one()`；worker 线程在 `run()` 中等待队列非空，取出请求后根据请求类型调用 `handleNewOrder()`、`handleCancelOrder()` 或 `handleQueryOrderBook()`。

请求处理完成后，worker 将 `MatchingEngine` 返回的结果序列化为 JSON，并通过 `MatchingRequest.callback` 返回给网络层。停止流程通过 `stopping_` 标志和条件变量唤醒实现，析构时会调用 `stop()` 并 join 线程。

并发安全方面，worker 队列自身由 worker mutex 保护；调用 `MatchingEngine` 时使用 dispatcher 传入的共享 `engine_mutex_`。这保证当前共享 engine 状态的一致性，但也意味着高并发下该锁可能成为瓶颈。

### 撮合引擎

`OrderBook` 使用两棵有序 map 维护买卖盘：

- 买盘：`std::map<Price, std::deque<Order>, std::greater<Price>>`，价格从高到低。
- 卖盘：`std::map<Price, std::deque<Order>, std::less<Price>>`，价格从低到高。

每个价格档位内部用 `std::deque<Order>` 维护 FIFO 顺序，因此订单簿支持价格优先、时间优先。`order_index_` 保存 `order_id -> side/price`，用于撤单时定位订单所在价格档位。

撮合逻辑在 `OrderBook::addOrder()` 中完成：新订单作为 taker，只要剩余数量大于 0 且与对手方最优价交叉，就与对手方队首 maker 成交。成交价取 maker 价格，成交数量取双方剩余数量较小值。maker 完全成交则从队列弹出并删除索引，部分成交则更新状态；taker 未完全成交时进入本方订单簿成为 resting order。

`MatchingEngine` 在订单簿外层维护多 symbol 订单簿、全局订单索引、成交列表和账户系统。下单时会先做 symbol、订单参数、重复 order id 校验，再调用 `AccountManager::freezeForOrder()` 冻结买单资金或卖单持仓。撮合产生 trade 后，`AccountManager::applyTrade()` 更新买卖双方现金和持仓。撤单时，`cancelOrder()` 会从订单簿移除订单，并释放未成交部分冻结资产。

订单状态覆盖 `NEW`、`PARTIALLY_FILLED`、`FILLED`、`CANCELLED`、`REJECTED`。撮合、撤单和拒单事件会写入 WAL，并提交给 `PersistenceWorker` 的 mock 持久化队列。

### 错误处理与失败归因

压测和报告中明确区分两类失败：

- `business_reject`：交易规则导致的正常拒单，例如 `INSUFFICIENT_POSITION` 表示卖单用户没有足够可用持仓，`INSUFFICIENT_CASH` 表示买单资金不足，`CANCEL_REJECTED` 表示撤单目标已经不可取消或不存在于可撤状态。
- `true_error`：系统级错误，例如连接建立失败、请求超时、WebSocket 异常、响应 JSON 解析失败等。

这一区分很重要：交易系统在真实业务中会正常拒绝不满足规则的订单，业务拒单不能说明服务不稳定。`true_error_rate` 才更能反映系统稳定性；`connection_errors` 和 `timeout_errors` 则可以暴露连接建立、连接中断、事件循环或响应链路上的问题。

服务端统一返回 `error_code`，压测脚本中的 `BUSINESS_ERROR_CODES` 会把业务错误码归类到 `business_rejects`，而把网络、超时、解析和 WebSocket 异常归类到 `true_errors`。这避免了把 `success=false` 粗暴地统计成系统失败。

### 压测统计模块

`benchmark/ws_benchmark.py` 使用 Python asyncio + websockets 创建并发 WebSocket 连接。每个连接对应一个 `user_id`，按参数生成下单、撤单和盘口查询请求，并记录每个请求的往返延迟。

mixed + init_position 场景会在正式压测前发送 `init_position`，为每个压测用户在 AAPL、MSFT、TSLA、NVDA 上预置持仓。这样 mixed 买卖压测中的 SELL 请求不会因为“压测用户初始没有持仓”而大量触发 `INSUFFICIENT_POSITION`，从而更真实地观察撮合链路、撤单链路和系统错误率。初始化请求单独统计为 `init_requests/init_success/init_failed`，不计入正式 `total_requests` 和 TPS。

脚本输出并落盘以下关键指标：

- TPS：单位时间完成的正式请求数。
- average latency / P50 / P95 / P99：平均延迟和尾延迟。
- `business_reject_rate`：业务拒单比例。
- `true_error_rate`：真实系统错误比例。
- `connection_errors`：连接建立或连接生命周期异常。
- `timeout_errors`：请求响应超时。
- `latest_result.json`、`history_results.jsonl`、`comparison.md`：最近结果、历史结果和对比表。

## 压测结果

数据来源：`benchmark/report.md`。环境为本机单机压测：macOS 26.3、Apple M5、16 GB 内存、poll、4 IO threads、async matching workers，服务端命令为 `./build/trading_engine --io-threads 4 --poller poll --matching-workers on`。

| 场景 | 并发连接数 | 请求数 | TPS | P95 | P99 | connection_errors | timeout_errors | true_error_rate | business_reject_rate |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mixed + init_position | 1000 | 100000 | 27080.48 req/s | 36.1685 ms | 38.0985 ms | 0 | 0 | 0.0 | 0.11424 |

补充边界：

- 500 连接 mixed + init_position：TPS 25449.21 req/s，P99 21.0741 ms，connection_errors 0，true_error_rate 0。
- 2000 连接开始出现大量连接建立失败，首跑 `connection_errors=1558`，重试 `connection_errors=1573`，不能写作稳定支持 2000 连接。
- 3000 连接即使降低每连接请求数并加入 1ms 间隔，仍出现 `connection_errors=2968`，属于当前本机环境下的不可承受区间。

## 结果解读

- 1000 concurrent connections 表明服务端在本机 poll 环境下可以维持 1000 个并发 WebSocket 连接完成一轮 mixed 业务压测。
- 100000 requests 表明该结果来自一定规模的请求集，不是单次功能验证。
- TPS 27080.48 req/s 表示本机环境下服务端和客户端组合能够完成约 2.7 万正式请求每秒；该数值不包含 `init_position` 初始化请求。
- P99 38.0985 ms 表明 99% 正式请求在约 38.1 ms 内完成，可用于观察尾延迟表现。
- connection_errors=0 表明 1000 连接稳定档没有出现连接建立失败或连接生命周期异常。
- timeout_errors=0 表明该档没有请求响应超时。
- true_error_rate=0 表明压测期间没有发现系统级失败，例如协议异常、连接错误、解析错误或超时。
- business_reject_rate=0.11424 不代表系统故障；该场景业务拒单主要来自 `CANCEL_REJECTED`，即撤单目标已经成交、不可取消或不再处于可撤状态。

## 构建与运行

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

```bash
./build/trading_engine --io-threads 4 --poller poll --matching-workers on
```

```bash
python3 benchmark/ws_benchmark.py --mode poll-multi-async-mixed-init-1000 --connections 1000 --orders-per-conn 100 --io-threads 4 --matching-workers on --init-before-benchmark --init-position 10000 --sell-ratio 0.3 --cancel-ratio 0.2 --query-ratio 0.1
```

Python 压测依赖为 `websockets`。当前 C++ 测试覆盖 order book、matching engine、account、MessageRouter sync/async、MatchingDispatcher、MatchingWorker、WebSocket codec、Poller、Metrics、WAL、AsyncLogger、PersistenceWorker 和 OrderPool；本机最近一次测试结果为 16/16 通过。

## 目录结构

```text
TradingEngine/
├── CMakeLists.txt              # C++17 / CMake 构建配置
├── include/
│   ├── engine/                 # OrderBook、MatchingEngine、Dispatcher、Worker、AccountManager
│   ├── net/                    # EventLoop、Poller、TcpServer、TcpConnection、WebSocket、MessageRouter
│   ├── storage/                # WAL、PersistenceWorker、MySQLPool stub
│   └── utils/                  # Metrics、AsyncLogger、OrderPool、TimeUtil
├── src/
│   ├── engine/                 # 撮合和账户实现
│   ├── net/                    # 网络接入和 WebSocket 实现
│   ├── storage/                # 日志和持久化 mock 实现
│   ├── utils/                  # 工具模块实现
│   └── main.cpp                # 服务端入口和启动参数解析
├── tests/                      # 16 个 C++ 测试目标
├── benchmark/
│   ├── ws_benchmark.py         # asyncio WebSocket 压测工具
│   ├── ws_client.py            # 简单 WebSocket 客户端
│   ├── compare_results.py      # 历史压测结果对比
│   ├── report.md               # 压测报告和瓶颈记录
│   └── history_results.jsonl   # 历史压测结果
├── docs/
│   └── resume.md               # 简历描述整理
├── sql/
│   └── init.sql                # MySQL 表结构设计
└── web/
    └── minimal_dashboard.html  # 简单页面原型
```

## 项目亮点

- 事件驱动网络层：使用非阻塞 socket、EventLoop、Poller 抽象和 Sub Reactor 线程池处理多连接 I/O。
- Linux epoll 支持：`EpollPoller` 在 Linux 下通过 `epoll_wait` 获取活跃 fd，减少高连接数下无效 fd 扫描；当前本机压测为 macOS poll。
- 路由与撮合解耦：`MessageRouter` 只负责协议消息到撮合请求的转换，异步模式通过 callback 返回响应。
- symbol 级撮合分发：`MatchingDispatcher` 根据 symbol 查找 worker，同一 symbol 请求进入同一 FIFO 队列。
- worker 内串行处理请求：`MatchingWorker` 单线程消费队列，保证同一 symbol 请求顺序；当前共享 `MatchingEngine` mutex 是已知瓶颈。
- 限价单撮合实现清晰：买盘降序、卖盘升序，价格档内 FIFO，实现价格优先、时间优先。
- error_code 驱动失败归因：服务端返回业务错误码，压测端据此区分业务拒单和系统错误。
- 压测指标关注稳定性：除 TPS 和延迟外，额外统计 `true_error_rate`、`connection_errors`、`timeout_errors`，避免只看吞吐数字。

## 当前限制与后续方向

- JSON 解析目前是轻量字符串解析，适合 prototype，后续可替换为结构化 JSON parser。
- `MatchingEngine` 仍有共享账户、订单索引和持久化状态，异步 worker 调用 engine 时需要共享 mutex，后续可做账户分片、订单索引分片或 actor 化。
- 当前本机极限压测显示 2000 连接开始出现连接建立失败，需要进一步区分服务端 accept/backlog、macOS poll、Python asyncio 客户端和系统网络栈限制。
- MySQL 目前体现为表结构和 MySQLPool stub，真实落库未接入主链路。
- Linux epoll 代码已实现，但 README 中的压测数据来自 macOS poll；后续应补充 Linux 环境下的 epoll 对比结果。
