# TradingEngine Benchmark Report

## 1. 项目简介

TradingEngine 是一个 C++17 高并发交易撮合系统，覆盖 WebSocket 服务端、主从 Reactor、poll/epoll 多路复用、按 symbol 分队列撮合、账户冻结/成交结算、WAL、异步日志、异步持久化、Metrics 和压测工具。

本报告用于记录真实压测结果。不要填写估算性能，所有指标都应来自 `benchmark/ws_benchmark.py` 和服务端/系统监控输出。

## 2. 测试环境

| item | value |
| --- | --- |
| CPU | Apple M5 |
| 内存 | 16 GB |
| 操作系统 | macOS 26.3 (Build 25D2125) |
| 编译器 | Apple clang 21.0.0 (clang-2100.0.123.102) |
| CMake 版本 | 4.3.4 |
| Build Type | Debug/Release |
| 是否 Linux epoll | 否，本次为 macOS poll 测试 |
| ulimit -n | 1048575 |
| 服务端命令 | 见对比测试矩阵 |
| 压测命令 | 见对比测试矩阵 |

## 3. 服务端启动方式

构建：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

poll 单线程 + 同步撮合：

```bash
./build/trading_engine --io-threads 0 --poller poll --matching-workers off
```

poll 多 IO 线程 + 同步撮合：

```bash
./build/trading_engine --io-threads 4 --poller poll --matching-workers off
```

poll 多 IO 线程 + 异步 MatchingWorkers：

```bash
./build/trading_engine --io-threads 4 --poller poll --matching-workers on
```

Linux epoll 多 IO 线程 + 异步 MatchingWorkers：

```bash
./build/trading_engine --io-threads 4 --poller epoll --matching-workers on
```

## 4. 压测脚本参数说明

```bash
python3 benchmark/ws_benchmark.py --help
```

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `--url` | `ws://127.0.0.1:9000` | WebSocket 服务地址 |
| `--connections` | `100` | 并发连接数 |
| `--orders-per-conn` | `100` | 每个连接发送请求数 |
| `--symbols` | `AAPL,MSFT,TSLA,NVDA` | 随机下单 symbol 集合 |
| `--cancel-ratio` | `0.2` | 撤单请求比例 |
| `--query-ratio` | `0.1` | 查询盘口请求比例 |
| `--sell-ratio` | `0.0` | 非 buy-only 时卖单比例 |
| `--init-position` | `0` | benchmark/dev 初始化持仓数量，不默认开启 |
| `--init-position-symbols` | `AAPL,MSFT,TSLA,NVDA` | 初始化持仓 symbol 列表 |
| `--init-before-benchmark` | `false` | 每个连接建立后先发 `init_position`，初始化请求不计入正式 `total_requests` |
| `--subscribe` | `false` | 是否先订阅盘口 |
| `--interval-ms` | `0` | 单连接内请求间隔 |
| `--timeout` | `5` | 单请求超时秒数 |
| `--mode` | `manual` | 结果记录标签 |
| `--io-threads` | `0` | 仅记录服务端 IO 线程数 |
| `--matching-workers` | `on` | 仅记录撮合 worker 模式 |

结果文件：

- `benchmark/latest_result.json`: 最近一次结果。
- `benchmark/history_results.jsonl`: 历史结果，每行一个 JSON。

## 5. 压测命令示例

100 连接：

```bash
python3 benchmark/ws_benchmark.py --mode poll-single-sync --connections 100 --orders-per-conn 100 --io-threads 0 --matching-workers off
```

1000 连接：

```bash
python3 benchmark/ws_benchmark.py --mode poll-multi-async --connections 1000 --orders-per-conn 100 --io-threads 4 --matching-workers on
```

5000 连接：

```bash
python3 benchmark/ws_benchmark.py --mode epoll-multi-async --connections 5000 --orders-per-conn 50 --interval-ms 1 --io-threads 4 --matching-workers on
```

## 6. 对比测试矩阵

| mode | server command | benchmark mode |
| --- | --- | --- |
| poll single-thread + sync matching | `./build/trading_engine --io-threads 0 --poller poll --matching-workers off` | `poll-single-sync` |
| poll multi-io-thread + sync matching | `./build/trading_engine --io-threads 4 --poller poll --matching-workers off` | `poll-multi-sync` |
| poll multi-io-thread + async matching workers | `./build/trading_engine --io-threads 4 --poller poll --matching-workers on` | `poll-multi-async` |
| epoll multi-io-thread + async matching workers | `./build/trading_engine --io-threads 4 --poller epoll --matching-workers on` | `epoll-multi-async` |

## 7. 指标表格

| mode | connections | total_requests | success_requests | failed_requests | TPS | avg_latency_ms | p50_latency_ms | p95_latency_ms | p99_latency_ms | error_rate | CPU | memory |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| poll single-thread + sync matching | 500 | 50000 | 32497 | 17503 | 31092.57 | 14.0067 | 14.4571 | 15.2835 | 16.4234 | 0.35006 | 未采集 | 未采集 |
| poll multi-io-thread + sync matching | 500 | 50000 | 32640 | 17360 | 30601.47 | 14.4463 | 14.7735 | 16.5292 | 17.9964 | 0.3472 | 未采集 | 未采集 |
| poll multi-io-thread + async matching workers | 500 | 50000 | 32293 | 17707 | 30766.34 | 14.2849 | 14.5402 | 17.2397 | 18.5884 | 0.35414 | 未采集 | 未采集 |
| epoll multi-io-thread + async matching workers | 未测试：需要 Linux 环境 | 未测试 | 未测试 | 未测试 | 未测试 | 未测试 | 未测试 | 未测试 | 未测试 | 未测试 | 未采集 | 未采集 |

### 分类统计后的补充结果

| mode | connections | total_requests | success_requests | business_rejects | true_errors | TPS | avg_latency_ms | p95_latency_ms | p99_latency_ms | business_reject_rate | true_error_rate |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| poll-multi-async-buy-only | 500 | 50000 | 50000 | 0 | 0 | 30366.19 | 14.0515 | 16.8501 | 18.0953 | 0.0 | 0.0 |
| poll-multi-async-mixed | 500 | 50000 | 46471 | 3529 | 0 | 31016.73 | 14.1548 | 17.6152 | 19.5425 | 0.07058 | 0.0 |

## 8. 结果分析模板

本次 macOS poll 对比测试均为 500 连接、每连接 100 请求，总请求数 50000。三种模式连接错误均为 0，TPS 约 3.06w-3.11w req/s，平均延迟约 14-14.45 ms。

初版压测脚本把所有 `success=false` 都算作 failed/message_errors，导致业务拒单和系统错误混在一起。第九阶段加入分类统计后，buy-only 稳定链路压测 true_error_rate 为 0，business_reject_rate 为 0；mixed 混合业务压测 true_error_rate 为 0，business_reject_rate 为 0.07058，主要来自 `INSUFFICIENT_POSITION`，即卖单用户没有初始持仓。

本轮未采集 CPU 和 memory，因此表格中保留“未采集”。Linux epoll 模式未在 Linux 环境执行，因此不填写 epoll 性能数据。

## 9. 失败请求归因说明

业务拒单不等于系统错误。交易系统正常拒绝资金不足、持仓不足、撤单失败、非法 symbol 等请求，这些应归类为 business_rejects，而不是网络/协议/服务稳定性错误。

稳定性更应关注：

- connection_errors
- timeout_errors
- parse_errors
- websocket_errors
- true_error_rate

业务压测建议分两类跑：

稳定链路压测：

```bash
python3 benchmark/ws_benchmark.py \
  --mode poll-multi-async-buy-only \
  --connections 500 \
  --orders-per-conn 100 \
  --io-threads 4 \
  --matching-workers on \
  --buy-only \
  --cancel-ratio 0 \
  --query-ratio 0.1
```

混合业务压测：

```bash
python3 benchmark/ws_benchmark.py \
  --mode poll-multi-async-mixed-init-500 \
  --connections 500 \
  --orders-per-conn 100 \
  --io-threads 4 \
  --matching-workers on \
  --init-before-benchmark \
  --init-position 10000 \
  --sell-ratio 0.3 \
  --cancel-ratio 0.2 \
  --query-ratio 0.1
```

## 10. mixed + init_position 极限压测结果

本阶段新增 benchmark/dev 专用 `init_position` WebSocket 管理接口，压测脚本可在正式请求前为每个连接对应用户预置 AAPL/MSFT/TSLA/NVDA 持仓。该接口只用于压测初始化，不作为生产交易接口宣传；初始化请求单独统计为 `init_requests/init_success/init_failed`，不计入正式 `total_requests`。

服务端命令：

```bash
./build/trading_engine --io-threads 4 --poller poll --matching-workers on
```

| mode | connections | orders_per_conn | total_requests | init_success | init_failed | success_requests | business_rejects | true_errors | TPS | avg_latency_ms | p95_latency_ms | p99_latency_ms | business_reject_rate | true_error_rate | connection_errors | timeout_errors | bottleneck / notes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| poll-multi-async-mixed-init-500 | 500 | 100 | 50000 | 2000 | 0 | 44358 | 5642 | 0 | 25449.21 | 14.8362 | 18.3816 | 21.0741 | 0.11284 | 0.0 | 0 | 0 | 稳定完成；`INSUFFICIENT_POSITION=0`，业务拒单来自 `CANCEL_REJECTED` |
| poll-multi-async-mixed-init-1000 | 1000 | 100 | 100000 | 4000 | 0 | 88576 | 11424 | 0 | 27080.48 | 31.5463 | 36.1685 | 38.0985 | 0.11424 | 0.0 | 0 | 0 | 稳定完成；`INSUFFICIENT_POSITION=0`，P99 较 500 档上升但无系统错误 |
| poll-multi-async-mixed-init-2000 | 2000 | 100 | 44200 | 1768 | 0 | 39292 | 4908 | 1558 | 18978.46 | 13.2619 | 16.6696 | 18.5428 | 0.111041 | 0.035249 | 1558 | 0 | 未稳定完成；大量连接建立失败，正式请求数远低于计划 200000 |
| poll-multi-async-mixed-init-2000-retry | 2000 | 100 | 42700 | 1708 | 0 | 37875 | 4825 | 1573 | 19501.96 | 11.9766 | 17.3905 | 20.7955 | 0.112998 | 0.036838 | 1573 | 0 | 重试仍失败，确认 2000 档为当前环境瓶颈区间 |
| poll-multi-async-mixed-init-3000 | 3000 | 50 | 1600 | 128 | 0 | 1439 | 161 | 2968 | 1204.25 | 0.2435 | 0.4711 | 1.2483 | 0.100625 | 1.855 | 2968 | 0 | 不可承受；几乎全部连接失败，低延迟没有代表性 |
| poll-multi-async-mixed-init-4000 | 4000 | 50 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 已在 2000/3000 档触发停止条件，未继续制造无意义失败数据 |
| poll-multi-async-mixed-init-5000 | 5000 | 50 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 未执行 | 已在 2000/3000 档触发停止条件，未继续制造无意义失败数据 |

结论：

- 本机 macOS + poll + 4 IO threads + async matching workers 下，mixed + init_position 稳定通过的最高档是 1000 连接、100000 正式请求，`true_error_rate=0`、`connection_errors=0`、`timeout_errors=0`、P99 38.0985 ms。
- 2000 连接开始出现瓶颈，首跑 `connection_errors=1558`，重试 `connection_errors=1573`，并且正式请求数只完成约 4.27w-4.42w，不能写成稳定支持 2000 连接。
- 3000 连接即使降到每连接 50 请求并加 1ms 间隔，仍出现 `connection_errors=2968`，属于不可承受区间。
- 本次瓶颈表现主要是连接建立失败，不是业务撮合拒单；服务端进程未崩溃，`ulimit -n=1048575`，更可能是本机 macOS poll 服务端 accept/backlog、Python asyncio 客户端并发建连、或本机网络栈组合限制。未采集 CPU/memory，不能进一步断言纯服务端 CPU 瓶颈。
- `init_position` 后 `INSUFFICIENT_POSITION` 从第九阶段 mixed 的 3529 降为 0；新的业务拒单主要是 `CANCEL_REJECTED`，即撤单目标已成交、不可取消或不再存在，属于业务拒单，不计为 true error。

## 11. 瓶颈分析模板

- 网络层：poll fd 扫描、epoll 事件处理、写缓冲 flush、慢连接。
- 协议层：WebSocket frame 解析、JSON 字符串解析。
- 撮合层：单 symbol 顺序撮合、共享 MatchingEngine mutex、账户/订单索引共享。
- 存储层：WAL flush、PersistenceWorker 队列、未来 MySQL 写入。
- 客户端：Python asyncio 单机压测能力、ulimit、端口耗尽。

本次观察：

- 500 连接下 connection_errors 为 0，说明本机小规模连接建立稳定。
- 第九阶段归因后，mixed 压测业务拒单来自 insufficient_position，说明 sell 请求在未预置持仓时会被正确拒绝。
- 多 IO 线程与异步 MatchingWorkers 在本轮 macOS poll 测试中没有明显吞吐优势，可能受 Python 客户端、poll 扫描、轻量业务路径、共享 MatchingEngine mutex 等因素影响。
- 本次未采集 CPU/memory，无法判断瓶颈更偏 CPU、锁竞争还是客户端侧。

本次 mixed + init_position 极限压测补充观察：

- 1000 连接仍为稳定通过档。
- 2000 连接及以上主要失败在连接建立阶段，不能作为稳定吞吐指标。
- 4000/5000 未执行，原因是 2000/3000 已触发停止条件。

## 12. 后续优化方向

- 账户分片。
- 订单索引分片。
- actor 化 MatchingEngine。
- 无锁队列。
- 批量撮合。
- 更高效 JSON parser。
- 写缓冲背压。
- 慢连接踢除。
- 批量 WAL 和异步持久化聚合提交。
- 行情/盘口增量推送。
