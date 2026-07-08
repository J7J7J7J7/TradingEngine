#!/usr/bin/env python3

import asyncio
import json

import websockets


async def main() -> None:
    uri = "ws://127.0.0.1:9000"
    async with websockets.connect(uri) as ws:
        new_order = {
            "type": "new_order",
            "user_id": 1,
            "symbol": "AAPL",
            "side": "BUY",
            "price": 180.5,
            "quantity": 100,
        }
        await ws.send(json.dumps(new_order))
        print(await ws.recv())

        query = {"type": "query_orderbook", "symbol": "AAPL", "depth": 5}
        await ws.send(json.dumps(query))
        print(await ws.recv())

        cancel = {"type": "cancel_order", "user_id": 1, "order_id": 10001}
        await ws.send(json.dumps(cancel))
        print(await ws.recv())


if __name__ == "__main__":
    asyncio.run(main())
