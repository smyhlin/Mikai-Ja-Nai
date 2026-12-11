"""Independent byte accounting and bounded prefix delivery for the GPU fixture.

These are test-server observations, never producer-reported fetch percentages.
A gated suffix makes a whole-file staging implementation fail to open playback.
"""
from __future__ import annotations

import json
from pathlib import Path
import subprocess
import threading
import time


def probe_media(path: Path) -> dict:
    result = subprocess.run([
        "ffprobe", "-v", "error", "-show_entries",
        "stream=codec_type,width,height,r_frame_rate,duration:format=duration",
        "-of", "json", str(path),
    ], check=True, capture_output=True, text=True, timeout=20)
    data = json.loads(result.stdout)
    video = next(stream for stream in data["streams"] if stream["codec_type"] == "video")
    numerator, denominator = (int(value) for value in video["r_frame_rate"].split("/"))
    return {
        "width": video["width"], "height": video["height"],
        "fpsNumerator": numerator, "fpsDenominator": denominator,
        "duration": float(data["format"]["duration"]),
        "audio": any(stream["codec_type"] == "audio" for stream in data["streams"]),
        "bytes": path.stat().st_size,
    }


class CaseTrace:
    def __init__(self, name: str, info: dict, gated: bool):
        self.name = name
        self.info = info
        self.started = time.monotonic()
        self.gated = gated
        # Enough source for multiple HLS segments, while the suffix remains
        # unavailable until the browser records its first processed frames.
        self.prefix_bytes = int(info["bytes"] * 0.45) if gated else info["bytes"]
        self.released = threading.Event()
        if not gated:
            self.released.set()
        self.lock = threading.Lock()
        self.intervals: list[tuple[int, int]] = []
        self.requests = 0
        self.active_requests = 0
        self.bytes_served = 0
        self.next_chunk_at = self.started
        self.rate = max(32768, info["bytes"] / max(info["duration"], 1) * 0.9)

    def opened(self):
        with self.lock:
            self.requests += 1
            self.active_requests += 1

    def closed(self):
        with self.lock:
            self.active_requests -= 1

    def permit(self, position: int, end: int) -> int:
        # Fast-start MP4 needs its opening metadata. A decoder may also request
        # the small tail to inspect container timing; this cannot cover the
        # withheld middle portion and is included in the unique-byte evidence.
        tail = max(self.prefix_bytes, self.info["bytes"] - 65536)
        while self.gated and not self.released.is_set() and self.prefix_bytes <= position < tail:
            self.released.wait(0.1)
        if self.gated and not self.released.is_set() and position < self.prefix_bytes:
            return min(end, self.prefix_bytes)
        return end

    def throttle(self, size: int):
        if not self.gated:
            return
        with self.lock:
            now = time.monotonic()
            target = max(now, self.next_chunk_at)
            self.next_chunk_at = target + size / self.rate
        remaining = target - time.monotonic()
        if remaining > 0:
            # Releasing a finished/cancelled case also unblocks its HTTP threads.
            self.released.wait(remaining)

    def sent(self, begin: int, end: int):
        with self.lock:
            self.bytes_served += end - begin
            intervals = self.intervals + [(begin, end)]
            merged: list[tuple[int, int]] = []
            for first, last in sorted(intervals):
                if merged and first <= merged[-1][1]:
                    merged[-1] = (merged[-1][0], max(last, merged[-1][1]))
                else:
                    merged.append((first, last))
            self.intervals = merged

    def snapshot(self) -> dict:
        with self.lock:
            return {
                "name": self.name, "elapsedSeconds": time.monotonic() - self.started,
                "source": self.info, "totalBytes": self.info["bytes"],
                "bytesServed": self.bytes_served,
                "uniqueBytesServed": sum(end - begin for begin, end in self.intervals),
                "servedRanges": [list(interval) for interval in self.intervals],
                "requests": self.requests, "activeRequests": self.active_requests,
                "prefixBytes": self.prefix_bytes,
                "suffixReleased": self.released.is_set(), "gated": self.gated,
            }


class SourceTrace:
    def __init__(self, media: Path, completion: Path, hls: Path):
        self.info = {"main": probe_media(media), "completion": probe_media(completion)}
        self.hls = hls
        self.segments: dict[str, tuple[Path, int]] = {}
        total = 0
        for name in hls.read_text().splitlines():
            if not name or name.startswith("#"):
                continue
            segment = hls.parent / name
            if segment.parent != hls.parent or not segment.is_file():
                raise ValueError("invalid generated HLS segment")
            self.segments[name] = (segment, total)
            total += segment.stat().st_size
        self.info["hls"] = {**probe_media(hls), "bytes": total}
        self.lock = threading.Lock()
        self.current: CaseTrace | None = None

    def begin(self, name: str, source: str, gated: bool):
        if source not in self.info or not name or len(name) > 100:
            raise ValueError("invalid fixture case")
        with self.lock:
            if self.current:
                self.current.released.set()
            self.current = CaseTrace(name, self.info[source], gated)
            return self.current.snapshot()

    def get(self) -> CaseTrace | None:
        with self.lock:
            return self.current

    def snapshot(self) -> dict:
        case = self.get()
        return case.snapshot() if case else {"active": False}

    def release(self):
        case = self.get()
        if case:
            case.released.set()
        return self.snapshot()
