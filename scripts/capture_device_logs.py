#!/usr/bin/env python3
"""Follow one panel's ESPHome logs and save a timestamped local transcript."""
from __future__ import annotations

import argparse
import asyncio
from contextlib import suppress
from datetime import datetime, timezone
import math
import os
from pathlib import Path
import re
import sys

LOG_FILENAME = "device.log"
RECONNECT_DELAY = 2


def timestamp():
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


def positive(value):
    number = float(value)
    if not math.isfinite(number) or number <= 0:
        raise argparse.ArgumentTypeError("must be a finite positive number")
    return number


def safe_log(text, limit=1000):
    text = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", text)
    text = re.sub(r"https?://\S+", "<url>", text)
    return re.sub(r"(?i)(password|token|api_key|authorization)(\s*[:=]\s*)(?:(?:Bearer|Basic)\s+)?\S+",
                  r"\1\2<redacted>", text)[:limit]


def log_text(message):
    text = message.message
    return text.decode("utf-8", errors="replace") if isinstance(text, bytes) else str(text)


def native_client(factory, host, port, client_info):
    return factory(host, port, os.environ.get("ESPCONTROL_API_PASSWORD"),
                   noise_psk=os.environ.get("ESPCONTROL_API_NOISE_PSK"),
                   client_info=client_info, provide_time=False, keepalive=5.0)


def open_transcript(output):
    return open(output / LOG_FILENAME, "x", encoding="utf-8", buffering=1,
                opener=lambda path, flags: os.open(path, flags, 0o600))


def connection_message(info, reconnecting):
    status = "Reconnected" if reconnecting else "Connected"
    return (f"{status} to {info.name} ({info.model}), "
            f"project {info.project_version or 'unknown'}, ESPHome {info.esphome_version}, "
            f"built {info.compilation_time or 'unknown'}")


class LogCapture:
    def __init__(self, transcript, live=None):
        self.transcript = transcript
        self.live = live

    def write(self, text):
        # Keep each event on one line, including any embedded newlines or controls.
        text = re.sub(r"[\x00-\x1f\x7f]", lambda match: repr(match[0])[1:-1], safe_log(text, limit=None))
        line = f"{timestamp()} {text}\n"
        self.transcript.write(line)
        if self.live is not None:
            self.live.write(line)
            self.live.flush()


async def follow(args, capture, client_factory, level, api_error, connected):
    mac_address = None
    while True:
        disconnected = asyncio.Event()
        log_error = None
        client = native_client(client_factory, args.host, args.api_port, "EspControl Log Capture")

        async def on_stop(expected, signal=disconnected):
            signal.set()

        def on_log(message):
            nonlocal log_error
            if log_error is not None:
                return
            try:
                capture.write(log_text(message))
            except OSError as exc:
                log_error = exc
                disconnected.set()

        try:
            try:
                await asyncio.wait_for(
                    client.connect(on_stop=on_stop, login=True, log_errors=False), args.timeout)
                info = await asyncio.wait_for(client.device_info(), args.timeout)
                if connected.is_set() and info.mac_address != mac_address:
                    capture.write("Device identity changed, stopping capture")
                    return 1
                capture.write(connection_message(info, reconnecting=connected.is_set()))
                client.subscribe_logs(on_log, log_level=level, dump_config=False)
            except (asyncio.TimeoutError, api_error) as exc:
                capture.write(f"Connection failed ({type(exc).__name__}), retrying")
            else:
                connected.set()
                mac_address = info.mac_address
                await disconnected.wait()
                if log_error is not None:
                    raise log_error
                capture.write("Disconnected, retrying")
        finally:
            with suppress(Exception):
                await asyncio.wait_for(client.disconnect(), args.timeout)
        await asyncio.sleep(RECONNECT_DELAY)


async def run_capture(args, client_factory, level, api_error):
    args.output.mkdir(parents=True, exist_ok=False)
    with open_transcript(args.output) as transcript:
        capture = LogCapture(transcript, live=sys.stdout)
        capture.write(f"Following {args.host}:{args.api_port} at {args.level.upper()}. Saving to {args.output / LOG_FILENAME}")
        connected = asyncio.Event()
        try:
            return await asyncio.wait_for(follow(args, capture, client_factory, level, api_error, connected), args.duration)
        except asyncio.TimeoutError:
            capture.write("Capture finished" if connected.is_set() else "Capture finished without connecting")
            return 0 if connected.is_set() else 1
        except asyncio.CancelledError:
            capture.write("Capture stopped")
            raise


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="explicit device hostname or IP")
    parser.add_argument("--api-port", type=int, default=6053)
    parser.add_argument("--level", choices=("error", "warn", "info", "debug"), default="info")
    parser.add_argument("--duration", type=positive, help="capture seconds (default: until Ctrl+C)")
    parser.add_argument("--timeout", type=positive, default=5, help="per-request timeout seconds")
    parser.add_argument("--output", type=Path, help="new directory for device.log")
    args = parser.parse_args(argv)
    if not args.host or re.search(r"[/@\s]", args.host):
        parser.error("--host must be a hostname/IP, without a URL")
    if not 1 <= args.api_port <= 65535:
        parser.error("--api-port must be between 1 and 65535")
    if args.output is None:
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
        args.output = Path("build/device-logs") / stamp
    try:
        from aioesphomeapi import APIClient, APIConnectionError, LogLevel
    except ImportError:
        print("Install the pinned ESPHome Python environment first.", file=sys.stderr)
        return 2
    try:
        return asyncio.run(run_capture(args, APIClient, LogLevel["LOG_LEVEL_" + args.level.upper()], APIConnectionError))
    except KeyboardInterrupt:
        return 130
    except FileExistsError:
        print("--output must name a new directory, to preserve existing evidence", file=sys.stderr)
        return 2
    except OSError as exc:
        print(f"Could not save device logs: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
