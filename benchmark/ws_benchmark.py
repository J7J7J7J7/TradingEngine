#!/usr/bin/env python3

import argparse
import asyncio
import json
import random
import statistics
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

try:
    import websockets
except ImportError:  # pragma: no cover - user-facing dependency hint
    websockets = None


BUSINESS_ERROR_CODES = {
    "INVALID_SYMBOL",
    "INSUFFICIENT_CASH",
    "INSUFFICIENT_POSITION",
    "ORDER_NOT_FOUND",
    "ORDER_ALREADY_FILLED",
    "ORDER_ALREADY_CANCELLED",
    "CANCEL_REJECTED",
}

BREAKDOWN_FIELDS = [
    "init_requests",
    "init_success",
    "init_failed",
    "connection_errors",
    "timeout_errors",
    "parse_errors",
    "websocket_errors",
    "business_rejects",
    "insufficient_cash",
    "insufficient_position",
    "invalid_symbol",
    "order_not_found",
    "cancel_rejected",
    "order_already_filled",
    "order_already_cancelled",
    "unknown_business_errors",
    "new_order_sent",
    "new_order_success",
    "new_order_rejected",
    "cancel_order_sent",
    "cancel_order_success",
    "cancel_order_rejected",
    "query_orderbook_sent",
    "query_orderbook_success",
    "query_orderbook_failed",
]


def percentile(values: list[float], percent: float) -> float:
    if not values:
        return 0.0
    sorted_values = sorted(values)
    index = int((len(sorted_values) - 1) * percent)
    return sorted_values[index]


def make_order(user_id: int, symbols: list[str], args: argparse.Namespace) -> dict[str, Any]:
    side = "BUY"
    if not args.buy_only and random.random() < args.sell_ratio:
        side = "SELL"
    return {
        "type": "new_order",
        "user_id": user_id,
        "symbol": random.choice(symbols),
        "side": side,
        # Keep the stable benchmark notional small enough to avoid exhausting 100k USD too quickly.
        "price": round(random.uniform(1.0, 10.0), 2),
        "quantity": random.randint(1, 10),
    }


def make_init_position(user_id: int, symbol: str, quantity: int) -> dict[str, Any]:
    return {
        "type": "init_position",
        "user_id": user_id,
        "symbol": symbol,
        "quantity": quantity,
    }


def empty_stats() -> dict[str, Any]:
    stats: dict[str, Any] = {
        "total_requests": 0,
        "success_requests": 0,
        "failed_requests": 0,
        "true_errors": 0,
        "message_errors": 0,
        "latencies_ms": [],
    }
    for field in BREAKDOWN_FIELDS:
        stats[field] = 0
    return stats


async def send_request(ws: Any, payload: dict[str, Any], timeout: float) -> tuple[str, float, dict[str, Any] | None]:
    started = time.perf_counter()
    try:
        await ws.send(json.dumps(payload, separators=(",", ":")))
        raw = await asyncio.wait_for(ws.recv(), timeout=timeout)
        latency_ms = (time.perf_counter() - started) * 1000.0
        try:
            response = json.loads(raw)
        except json.JSONDecodeError:
            return "parse_error", latency_ms, None
        if not isinstance(response, dict):
            return "parse_error", latency_ms, None
        return "ok", latency_ms, response
    except asyncio.TimeoutError:
        latency_ms = (time.perf_counter() - started) * 1000.0
        return "timeout_error", latency_ms, None
    except Exception:
        latency_ms = (time.perf_counter() - started) * 1000.0
        return "websocket_error", latency_ms, None


def request_type(payload: dict[str, Any]) -> str:
    return str(payload.get("type", "unknown"))


def record_sent(stats: dict[str, Any], payload: dict[str, Any]) -> None:
    kind = request_type(payload)
    if kind == "new_order":
        stats["new_order_sent"] += 1
    elif kind == "cancel_order":
        stats["cancel_order_sent"] += 1
    elif kind == "query_orderbook":
        stats["query_orderbook_sent"] += 1


def is_success_response(response: dict[str, Any]) -> bool:
    if response.get("success") is True:
        return True
    return response.get("type") == "orderbook_snapshot"


def business_field_for_code(code: str) -> str:
    return {
        "INSUFFICIENT_CASH": "insufficient_cash",
        "INSUFFICIENT_POSITION": "insufficient_position",
        "INVALID_SYMBOL": "invalid_symbol",
        "ORDER_NOT_FOUND": "order_not_found",
        "CANCEL_REJECTED": "cancel_rejected",
        "ORDER_ALREADY_FILLED": "order_already_filled",
        "ORDER_ALREADY_CANCELLED": "order_already_cancelled",
    }.get(code, "unknown_business_errors")


def classify_response(
    stats: dict[str, Any],
    payload: dict[str, Any],
    status: str,
    response: dict[str, Any] | None,
    strict_success: bool,
) -> tuple[bool, bool]:
    kind = request_type(payload)
    if status == "timeout_error":
        stats["timeout_errors"] += 1
        stats["true_errors"] += 1
        return False, False
    if status == "parse_error":
        stats["parse_errors"] += 1
        stats["true_errors"] += 1
        return False, False
    if status == "websocket_error":
        stats["websocket_errors"] += 1
        stats["true_errors"] += 1
        return False, False
    if response is None:
        stats["parse_errors"] += 1
        stats["true_errors"] += 1
        return False, False

    if is_success_response(response):
        stats["success_requests"] += 1
        if kind == "new_order":
            stats["new_order_success"] += 1
        elif kind == "cancel_order":
            stats["cancel_order_success"] += 1
        elif kind == "query_orderbook":
            stats["query_orderbook_success"] += 1
        return True, False

    code = str(response.get("error_code", "UNKNOWN_BUSINESS_ERROR"))
    if code in BUSINESS_ERROR_CODES and not strict_success:
        stats["business_rejects"] += 1
        stats[business_field_for_code(code)] += 1
        if kind == "new_order":
            stats["new_order_rejected"] += 1
        elif kind == "cancel_order":
            stats["cancel_order_rejected"] += 1
        elif kind == "query_orderbook":
            stats["query_orderbook_failed"] += 1
        return False, True

    stats["true_errors"] += 1
    stats["unknown_business_errors"] += 1
    if kind == "new_order":
        stats["new_order_rejected"] += 1
    elif kind == "cancel_order":
        stats["cancel_order_rejected"] += 1
    elif kind == "query_orderbook":
        stats["query_orderbook_failed"] += 1
    return False, False


def record_init_position(
    stats: dict[str, Any],
    status: str,
    response: dict[str, Any] | None,
) -> None:
    stats["init_requests"] += 1
    if status == "timeout_error":
        stats["timeout_errors"] += 1
        stats["true_errors"] += 1
        stats["init_failed"] += 1
        return
    if status == "parse_error":
        stats["parse_errors"] += 1
        stats["true_errors"] += 1
        stats["init_failed"] += 1
        return
    if status == "websocket_error":
        stats["websocket_errors"] += 1
        stats["true_errors"] += 1
        stats["init_failed"] += 1
        return
    if response is None:
        stats["parse_errors"] += 1
        stats["true_errors"] += 1
        stats["init_failed"] += 1
        return
    if response.get("type") == "init_position_result" and response.get("success") is True:
        stats["init_success"] += 1
        return
    stats["init_failed"] += 1


async def worker(conn_id: int, args: argparse.Namespace, symbols: list[str]) -> dict[str, Any]:
    user_id = conn_id + 1
    open_orders: set[int] = set()
    stats = empty_stats()

    try:
        async with websockets.connect(args.url, ping_interval=None, close_timeout=1) as ws:
            if args.init_before_benchmark and args.init_position > 0:
                init_symbols = [
                    item.strip() for item in args.init_position_symbols.split(",") if item.strip()
                ]
                for symbol in init_symbols:
                    payload = make_init_position(user_id, symbol, args.init_position)
                    status, _, response = await send_request(ws, payload, args.timeout)
                    record_init_position(stats, status, response)

            if args.subscribe:
                payload = {"type": "subscribe_orderbook", "symbol": random.choice(symbols)}
                status, latency, response = await send_request(ws, payload, args.timeout)
                stats["latencies_ms"].append(latency)
                classify_response(stats, payload, status, response, args.strict_success)

            for _ in range(args.orders_per_conn):
                roll = random.random()
                if roll < args.query_ratio:
                    payload = {
                        "type": "query_orderbook",
                        "symbol": random.choice(symbols),
                        "depth": 5,
                    }
                elif roll < args.query_ratio + args.cancel_ratio and open_orders:
                    payload = {
                        "type": "cancel_order",
                        "user_id": user_id,
                        "order_id": random.choice(tuple(open_orders)),
                    }
                else:
                    payload = make_order(user_id, symbols, args)

                record_sent(stats, payload)
                status, latency, response = await send_request(ws, payload, args.timeout)
                stats["total_requests"] += 1
                stats["latencies_ms"].append(latency)
                success, business_reject = classify_response(
                    stats, payload, status, response, args.strict_success
                )
                if success and response:
                    if response.get("type") == "order_result" and response.get("success"):
                        order_id = response.get("order_id")
                        if isinstance(order_id, int):
                            open_orders.add(order_id)
                    elif response.get("type") == "cancel_result" and response.get("success"):
                        order_id = response.get("order_id")
                        if isinstance(order_id, int):
                            open_orders.discard(order_id)
                elif business_reject and payload.get("type") == "cancel_order":
                    order_id = payload.get("order_id")
                    if isinstance(order_id, int):
                        open_orders.discard(order_id)

                if args.interval_ms > 0:
                    await asyncio.sleep(args.interval_ms / 1000.0)
    except Exception:
        stats["connection_errors"] += 1
        stats["true_errors"] += 1

    return stats


def merge_results(results: list[dict[str, Any]], elapsed: float, args: argparse.Namespace) -> dict[str, Any]:
    merged = empty_stats()
    for result in results:
        merged["latencies_ms"].extend(result["latencies_ms"])
        for key, value in result.items():
            if key != "latencies_ms":
                merged[key] = merged.get(key, 0) + value

    total_requests = merged["total_requests"]
    failed_requests = merged["business_rejects"] + merged["true_errors"]
    latencies = merged["latencies_ms"]
    output = {
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "mode": args.mode,
        "io_threads": args.io_threads,
        "matching_workers": args.matching_workers,
        "url": args.url,
        "connections": args.connections,
        "orders_per_conn": args.orders_per_conn,
        "init_before_benchmark": args.init_before_benchmark,
        "init_position": args.init_position,
        "init_position_symbols": args.init_position_symbols,
        "total_requests": total_requests,
        "success_requests": merged["success_requests"],
        "failed_requests": failed_requests,
        "business_rejects": merged["business_rejects"],
        "true_errors": merged["true_errors"],
        "total_time": round(elapsed, 4),
        "requests_per_second": round(total_requests / elapsed, 2) if elapsed > 0 else 0.0,
        "average_latency_ms": round(statistics.mean(latencies), 4) if latencies else 0.0,
        "p50_latency_ms": round(percentile(latencies, 0.50), 4),
        "p95_latency_ms": round(percentile(latencies, 0.95), 4),
        "p99_latency_ms": round(percentile(latencies, 0.99), 4),
        "max_latency_ms": round(max(latencies), 4) if latencies else 0.0,
        "network_error_rate": round(merged["true_errors"] / total_requests, 6) if total_requests else 0.0,
        "business_reject_rate": round(merged["business_rejects"] / total_requests, 6) if total_requests else 0.0,
        "true_error_rate": round(merged["true_errors"] / total_requests, 6) if total_requests else 0.0,
        # Legacy: failed_requests / total_requests. Includes business rejects and true errors.
        "error_rate": round(failed_requests / total_requests, 6) if total_requests else 0.0,
    }
    for field in BREAKDOWN_FIELDS:
        output[field] = merged[field]
    output["message_errors"] = merged["true_errors"]
    return output


def print_report(result: dict[str, Any]) -> None:
    print("\nTradingEngine WebSocket Benchmark Summary")
    print("=" * 52)
    print("Load")
    for key in ["mode", "url", "connections", "orders_per_conn", "io_threads", "matching_workers"]:
        print(f"{key:28s}: {result[key]}")
    print(f"{'total_requests':28s}: {result['total_requests']}")
    for key in ["init_requests", "init_success", "init_failed"]:
        print(f"{key:28s}: {result[key]}")
    print(f"{'duration_sec':28s}: {result['total_time']}")
    print(f"{'requests_per_second':28s}: {result['requests_per_second']}")
    print("-" * 52)
    print("Latency")
    for key in ["average_latency_ms", "p50_latency_ms", "p95_latency_ms", "p99_latency_ms", "max_latency_ms"]:
        print(f"{key:28s}: {result[key]}")
    print("-" * 52)
    print("Success / Reject / Error")
    for key in [
        "success_requests",
        "business_rejects",
        "true_errors",
        "failed_requests",
        "business_reject_rate",
        "true_error_rate",
        "error_rate",
    ]:
        print(f"{key:28s}: {result[key]}")
    print("-" * 52)
    print("Error breakdown")
    for key in [
        "insufficient_cash",
        "insufficient_position",
        "cancel_rejected",
        "order_not_found",
        "timeout_errors",
        "parse_errors",
        "websocket_errors",
        "connection_errors",
    ]:
        print(f"{key:28s}: {result[key]}")
    print("-" * 52)
    print("Request breakdown")
    for key in [
        "new_order_sent",
        "new_order_success",
        "new_order_rejected",
        "cancel_order_sent",
        "cancel_order_success",
        "cancel_order_rejected",
        "query_orderbook_sent",
        "query_orderbook_success",
        "query_orderbook_failed",
    ]:
        print(f"{key:28s}: {result[key]}")


async def run(args: argparse.Namespace) -> dict[str, Any]:
    symbols = [item.strip() for item in args.symbols.split(",") if item.strip()]
    started = time.perf_counter()
    tasks = [worker(i, args, symbols) for i in range(args.connections)]
    results = await asyncio.gather(*tasks, return_exceptions=False)
    elapsed = time.perf_counter() - started
    return merge_results(results, elapsed, args)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="TradingEngine WebSocket benchmark")
    parser.add_argument("--url", default="ws://127.0.0.1:9000")
    parser.add_argument("--connections", type=int, default=100)
    parser.add_argument("--orders-per-conn", type=int, default=100)
    parser.add_argument("--symbols", default="AAPL,MSFT,TSLA,NVDA")
    parser.add_argument("--cancel-ratio", type=float, default=0.2)
    parser.add_argument("--query-ratio", type=float, default=0.1)
    parser.add_argument("--sell-ratio", type=float, default=0.0)
    parser.add_argument("--buy-only", action="store_true")
    parser.add_argument("--init-position", type=int, default=0)
    parser.add_argument("--init-position-symbols", default="AAPL,MSFT,TSLA,NVDA")
    parser.add_argument("--init-before-benchmark", action="store_true")
    parser.add_argument("--strict-success", action="store_true")
    parser.add_argument("--subscribe", action="store_true")
    parser.add_argument("--interval-ms", type=int, default=0)
    parser.add_argument("--timeout", type=float, default=5.0)
    parser.add_argument("--mode", default="manual")
    parser.add_argument("--io-threads", type=int, default=0)
    parser.add_argument("--matching-workers", default="on")
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    if websockets is None:
        raise SystemExit("Missing dependency: pip install websockets")

    result = asyncio.run(run(args))
    print_report(result)

    output = Path(__file__).with_name("latest_result.json")
    history = Path(__file__).with_name("history_results.jsonl")
    try:
        output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(f"\nSaved latest result to {output}")
    except OSError as exc:
        print(f"\nFailed to write {output}: {exc}")
    try:
        with history.open("a", encoding="utf-8") as file:
            file.write(json.dumps(result, separators=(",", ":")) + "\n")
        print(f"Appended history result to {history}")
    except OSError as exc:
        print(f"Failed to append {history}: {exc}")


if __name__ == "__main__":
    main()
