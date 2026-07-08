#!/usr/bin/env python3

import argparse
import json
from pathlib import Path
from typing import Any


FIELDS = [
    "timestamp",
    "mode",
    "connections",
    "total_requests",
    "init_success",
    "init_failed",
    "success_requests",
    "business_rejects",
    "true_errors",
    "requests_per_second",
    "average_latency_ms",
    "p95_latency_ms",
    "p99_latency_ms",
    "business_reject_rate",
    "true_error_rate",
    "error_rate",
]


def load_history(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    rows: list[dict[str, Any]] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        try:
            rows.append(json.loads(line))
        except json.JSONDecodeError:
            continue
    return rows


def markdown_table(rows: list[dict[str, Any]]) -> str:
    header = "| " + " | ".join(FIELDS) + " |"
    sep = "| " + " | ".join(["---"] * len(FIELDS)) + " |"
    lines = [header, sep]
    for row in rows:
        lines.append("| " + " | ".join(str(row.get(field, "")) for field in FIELDS) + " |")
    return "\n".join(lines) + "\n"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Compare TradingEngine benchmark history")
    parser.add_argument("--limit", type=int, default=10)
    parser.add_argument("--output", default="")
    parser.add_argument(
        "--history",
        default=str(Path(__file__).with_name("history_results.jsonl")),
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    history_path = Path(args.history)
    rows = load_history(history_path)
    rows = rows[-args.limit :]
    table = markdown_table(rows)
    print(table)

    if args.output:
        output = Path(args.output)
        output.write_text(table, encoding="utf-8")
        print(f"Wrote comparison table to {output}")


if __name__ == "__main__":
    main()
