#!/usr/bin/env python3
"""Expose atomic Open Tourist 3 performance snapshots to Prometheus on loopback."""
import argparse
import json
import math
import os
from pathlib import Path
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

COUNTERS = {
    "frames": ("gt3_frames_total", "Game pictures presented"),
    "execute_seconds": ("gt3_render_execute_seconds_total", "CPU wall time executing renderer commands, including synchronous waits"),
    "present_wait_seconds": ("gt3_present_wait_seconds_total", "Wall time in frame submission and presentation"),
    "draw_calls": ("gt3_draw_calls_total", "Vulkan draws recorded, including presentation and overlays"),
    "texture_requests": ("gt3_texture_cache_requests_total", "Decoded texture cache lookups"),
    "texture_hits": ("gt3_texture_cache_hits_total", "Decoded textures reused from the cache"),
    "texture_misses": ("gt3_texture_cache_misses_total", "Decoded textures created on a cache miss"),
    "upload_bytes": ("gt3_texture_upload_bytes_total", "RGBA texture bytes uploaded, including movies, fonts and palettes"),
    "validation_errors": ("gt3_vulkan_validation_errors_total", "Vulkan validation errors, when validation is enabled"),
    "validation_warnings": ("gt3_vulkan_validation_warnings_total", "Vulkan validation warnings, when validation is enabled"),
}
GAUGES = {
    "uptime": ("gt3_game_uptime_seconds", "Time since the first presented picture"),
    "cache_entries": ("gt3_texture_cache_entries", "Resident decoded textures"),
    "cache_bytes": ("gt3_texture_cache_bytes", "Resident decoded texture pixel bytes, excluding allocation overhead"),
    "render_width": ("gt3_render_width_pixels", "Internal picture width"),
    "render_height": ("gt3_render_height_pixels", "Internal picture height"),
    "targets": ("gt3_render_targets", "Live color and depth surfaces"),
}
BOUNDS = ("0.00833333333333", "0.0166666666667", "0.02", "0.0333333333333", "0.05", "0.1", "+Inf")


def metric(name, kind, help_text, value):
    return f"# HELP {name} {help_text}\n# TYPE {name} {kind}\n{name} {value}\n"


def validate(snapshot):
    if snapshot.get("version") != 1:
        raise ValueError("unsupported snapshot version")
    for key in (*COUNTERS, *GAUGES, "pid", "frame_seconds", "frame_samples"):
        value = snapshot[key]
        if not isinstance(value, (float, int)) or not math.isfinite(value) or value < 0:
            raise ValueError(f"invalid {key}")
    buckets = snapshot["frame_buckets"]
    if len(buckets) != len(BOUNDS) or any(not isinstance(v, int) or v < 0 for v in buckets):
        raise ValueError("invalid frame buckets")
    if buckets != sorted(buckets) or buckets[-1] != snapshot["frame_samples"]:
        raise ValueError("inconsistent frame buckets")


def process_metrics(pid, proc=Path("/proc")):
    # Split after comm: executable names can contain spaces and parentheses.
    fields = (proc / str(pid) / "stat").read_text().rsplit(")", 1)[1].split()
    if fields[0] in ("Z", "X"):
        raise ValueError("game process exited")
    ticks = os.sysconf("SC_CLK_TCK")
    return (
        metric("gt3_process_cpu_seconds_total", "counter", "CPU time used by all game threads", (int(fields[11]) + int(fields[12])) / ticks)
        + metric("gt3_process_resident_memory_bytes", "gauge", "Game process resident memory", int(fields[21]) * os.sysconf("SC_PAGE_SIZE"))
        + metric("gt3_process_threads", "gauge", "Game process thread count", int(fields[17]))
    )


def render(snapshot_path, stale_after=5, now=None, proc=Path("/proc")):
    now = time.time() if now is None else now
    try:
        age = max(0, now - snapshot_path.stat().st_mtime)
        if age > stale_after or snapshot_path.stat().st_size > 65536:
            raise ValueError("stale or oversized snapshot")
        snapshot = json.loads(snapshot_path.read_text())
        validate(snapshot)
        pid = int(snapshot["pid"])
        if pid <= 0:
            raise ValueError("invalid pid")
        process = process_metrics(pid, proc)
    except (OSError, ValueError, KeyError, TypeError, IndexError):
        return metric("gt3_game_up", "gauge", "A running game has supplied a fresh snapshot", 0)
    output = metric("gt3_game_up", "gauge", "A running game has supplied a fresh snapshot", 1)
    output += metric("gt3_snapshot_age_seconds", "gauge", "Age of the latest atomic snapshot", age)
    for definitions, kind in ((COUNTERS, "counter"), (GAUGES, "gauge")):
        for key, (name, help_text) in definitions.items():
            output += metric(name, kind, help_text, snapshot[key])
    output += "# HELP gt3_frame_seconds Time between presented pictures, including pacing\n# TYPE gt3_frame_seconds histogram\n"
    for bound, value in zip(BOUNDS, snapshot["frame_buckets"]):
        output += f'gt3_frame_seconds_bucket{{le="{bound}"}} {value}\n'
    output += f'gt3_frame_seconds_sum {snapshot["frame_seconds"]}\ngt3_frame_seconds_count {snapshot["frame_samples"]}\n'
    return output + process


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--snapshot", type=Path, default=Path("/tmp/gt3pc-metrics.json"))
    parser.add_argument("--listen", default="127.0.0.1:9470")
    parser.add_argument("--stale-after", type=float, default=5)
    args = parser.parse_args()
    host, port = args.listen.rsplit(":", 1)
    if host not in ("127.0.0.1", "::1"):
        parser.error("the exporter must bind to loopback")

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/metrics":
                self.send_error(404)
                return
            body = render(args.snapshot, args.stale_after).encode("ascii")
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; version=0.0.4; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    ThreadingHTTPServer((host, int(port)), Handler).serve_forever()


if __name__ == "__main__":
    main()
