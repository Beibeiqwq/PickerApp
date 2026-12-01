#!/usr/bin/env python3
"""Small TLS TCP proxy for the picker web console.

The proxy forwards both HTTP and WebSocket upgrade traffic without inspecting
the payload, so the browser sees HTTPS/WSS while the ROS node stays on loopback.
"""

import argparse
import asyncio
import logging
import ssl
from typing import Optional


LOG = logging.getLogger("picker_tls_proxy")


async def relay(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    try:
        while True:
            data = await reader.read(64 * 1024)
            if not data:
                break
            writer.write(data)
            await writer.drain()
    except (ConnectionError, asyncio.IncompleteReadError, ssl.SSLError):
        pass
    finally:
        if not writer.is_closing():
            writer.close()
            try:
                await writer.wait_closed()
            except (ConnectionError, asyncio.CancelledError):
                pass


async def proxy_client(
    client_reader: asyncio.StreamReader,
    client_writer: asyncio.StreamWriter,
    upstream_host: str,
    upstream_port: int,
) -> None:
    upstream_writer: Optional[asyncio.StreamWriter] = None
    tasks = []
    try:
        upstream_reader, upstream_writer = await asyncio.open_connection(
            upstream_host, upstream_port)
        tasks = [
            asyncio.create_task(relay(client_reader, upstream_writer)),
            asyncio.create_task(relay(upstream_reader, client_writer)),
        ]
        await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
    except (ConnectionError, OSError) as exc:
        LOG.warning("proxy connection failed: %s", exc)
    finally:
        for task in tasks:
            if not task.done():
                task.cancel()
        if tasks:
            await asyncio.gather(*tasks, return_exceptions=True)
        if upstream_writer is not None and not upstream_writer.is_closing():
            upstream_writer.close()
            await upstream_writer.wait_closed()
        if not client_writer.is_closing():
            client_writer.close()
            await client_writer.wait_closed()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="TLS proxy for picker web console")
    parser.add_argument("--listen-address", default="0.0.0.0")
    parser.add_argument("--listen-port", type=int, default=8081)
    parser.add_argument("--upstream-address", default="127.0.0.1")
    parser.add_argument("--upstream-port", type=int, default=18081)
    parser.add_argument("--cert-file", required=True)
    parser.add_argument("--key-file", required=True)
    return parser.parse_args()


async def run(args: argparse.Namespace) -> None:
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(certfile=args.cert_file, keyfile=args.key_file)
    server = await asyncio.start_server(
        lambda reader, writer: proxy_client(
            reader, writer, args.upstream_address, args.upstream_port),
        args.listen_address,
        args.listen_port,
        ssl=tls,
    )
    LOG.info(
        "TLS proxy listening on %s:%d -> %s:%d",
        args.listen_address,
        args.listen_port,
        args.upstream_address,
        args.upstream_port,
    )
    async with server:
        await server.serve_forever()


def main() -> None:
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    try:
        asyncio.run(run(parse_args()))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
