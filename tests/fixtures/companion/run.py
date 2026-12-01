#!/usr/bin/env python3
"""Run Mikai Web against a synthetic catalogue through the isolated Qt launcher."""
from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit


TITLES = (
    "Dawn at Sea", "Circuit Garden", "Warm Winter",
    "Stars in Motion", "The Long Journey", "A very long title that should wrap cleanly on a phone",
    "A Licensed Story",
)


def handler(media: Path):
    class Upstream(BaseHTTPRequestHandler):
        def log_message(self, *_args):
            pass

        def do_GET(self):
            route = urlsplit(self.path)
            origin = f"http://127.0.0.1:{self.server.server_port}"
            items = [
                {"ids": {"mikai": f"sample-{n}"},
                 "titles": {"ua": title, "original": "Offline browser fixture"},
                 "year": 2025, "format": "TV",
                 "images": {"poster": {"medium": {"jpg": f"https://fixture.invalid/poster/{n}.svg"}}}}
                for n, title in enumerate(TITLES)
            ]
            mime = "application/json"
            if route.path == "/anime":
                params = parse_qs(route.query)
                search = params.get("search", [""])[0].casefold()
                page = max(1, int(params.get("page", ["1"])[0]))
                rows = [row for row in items if search in row["titles"]["ua"].casefold()]
                payload = {"ok": True, "page": page, "pages": max(1, math.ceil(len(rows) / 5)),
                           "result": rows[(page - 1) * 5:page * 5]}
            elif route.path.startswith("/anime/sample-"):
                parts = route.path.strip("/").split("/")
                try:
                    number = int(parts[1].removeprefix("sample-"))
                    row = items[number]
                except (ValueError, IndexError):
                    self.send_error(404)
                    return
                if len(parts) == 3 and parts[2] == "player":
                    sources = [{"provider": "direct", "embedUrl": origin + "/fixture.mp4"}]
                    releases = [
                        {"id": "dub", "kind": "voice", "teams": [{"name": "Fixture Dub"}],
                         "isCollab": False,
                         "episodes": [{"number": n, "sources": sources} for n in (1, 2)]},
                        {"id": "alternative", "kind": "voice", "teams": [{"name": "Alternative Dub"}],
                         "isCollab": False,
                         "episodes": [{"number": n, "sources": sources} for n in (1, 2)]},
                    ]
                    payload = {"ok": True, "result": {
                        "licensed": number == 6, "releases": [] if number == 6 else releases}}
                elif len(parts) == 2:
                    payload = {"ok": True, "result": {
                        **row, "description": "A synthetic catalogue for reproducible, offline browser checks. "
                        "The player and all media preparation use the production implementation.",
                        "licensed": number == 6, "studio": "Fixture studio"}}
                else:
                    self.send_error(404)
                    return
            elif route.path == "/fixture.mp4":
                size = media.stat().st_size
                begin, end = 0, size - 1
                requested = self.headers.get("Range", "")
                if requested.startswith("bytes="):
                    first, _, last = requested[6:].partition("-")
                    try:
                        begin = int(first) if first else max(0, size - int(last))
                        end = min(size - 1, int(last)) if first and last else size - 1
                    except ValueError:
                        self.send_error(416)
                        return
                    if begin > end or begin >= size:
                        self.send_error(416)
                        return
                self.send_response(206 if requested else 200)
                self.send_header("Content-Type", "video/mp4")
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Content-Length", str(end - begin + 1))
                if requested:
                    self.send_header("Content-Range", f"bytes {begin}-{end}/{size}")
                self.end_headers()
                try:
                    with media.open("rb") as stream:
                        stream.seek(begin)
                        remaining = end - begin + 1
                        while remaining:
                            chunk = stream.read(min(65536, remaining))
                            if not chunk:
                                break
                            self.wfile.write(chunk)
                            remaining -= len(chunk)
                except (BrokenPipeError, ConnectionResetError):
                    pass
                return
            else:
                self.send_error(404)
                return
            body = json.dumps(payload).encode()
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

    return Upstream


def wait_report(path: Path, process: subprocess.Popen):
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Qt fixture exited with {process.returncode}; inspect fixture.log")
        if path.exists():
            try:
                report = json.loads(path.read_text())
                if report.get("url"):
                    return report
            except (ValueError, OSError):
                pass
        time.sleep(0.05)
    raise RuntimeError("Qt fixture did not publish a LAN origin within 30 seconds")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--chrome", required=True, help="Path to an installed Chromium/Chrome executable")
    parser.add_argument("--media", type=Path, help="Optional existing 45-second H.264/AAC fixture")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    report, control = output / "session.json", output / "command"
    report.unlink(missing_ok=True)
    control.unlink(missing_ok=True)
    media = args.media.resolve() if args.media else output / "fixture.mp4"
    if not media.is_file():
        subprocess.run([
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
            "-f", "lavfi", "-i", "testsrc2=size=640x480:rate=24",
            "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000",
            "-t", "45", "-c:v", "libx264", "-preset", "ultrafast",
            "-pix_fmt", "yuv420p", "-g", "48", "-c:a", "aac",
            "-movflags", "+faststart", str(media),
        ], check=True, timeout=90)
    tests = json.loads(subprocess.check_output(
        ["ctest", "--test-dir", str(build), "--show-only=json-v1"], text=True))
    command = list(next(test["command"] for test in tests["tests"]
                        if test["name"] == "CompanionContracts"))
    suffix = ".exe" if os.name == "nt" else ""
    fixture = build / ("companion_browser_fixture" + suffix)
    if not fixture.is_file():
        raise RuntimeError("Build the companion_browser_fixture target first")
    command[1] = str(fixture)
    browser_command = list(command)
    browser_command[1] = shutil.which("node") or "node"
    server = ThreadingHTTPServer(("127.0.0.1", 0), handler(media))
    upstream = f"http://127.0.0.1:{server.server_port}"
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    command.extend(["--launcher-timeout-ms", "300000", upstream, str(report), str(control)])
    environment = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    # CTest applies this to the launcher too. Its Windows Qt dependencies must
    # resolve before the child has a chance to stage its isolated runtime.
    environment["PATH"] = command[4] + os.pathsep + environment.get("PATH", "")
    for option in ("--toolchain-bin", "--toolchain-bin-dir"):
        if option in command:
            environment["PATH"] = command[command.index(option) + 1] + os.pathsep + environment["PATH"]
    for key, directory in (("XDG_CONFIG_HOME", "config"), ("XDG_DATA_HOME", "data"),
                           ("XDG_CACHE_HOME", "cache")):
        environment[key] = str(output / directory)
    log = (output / "fixture.log").open("w")
    fixture_process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, env=environment)
    browser_result = None
    try:
        state = wait_report(report, fixture_process)
        # Node can be interrupted before its finally block closes Chromium.
        # The existing Linux subreaper / Windows job launcher owns that complete
        # tree as well, so a browser failure cannot strand descendant processes.
        browser_command.extend([
            "--launcher-timeout-ms", "240000", str(Path(__file__).with_name("browser.cjs").resolve()),
            state["url"], str(output), str(Path(args.chrome).resolve()), upstream,
        ])
        browser_result = subprocess.run(browser_command, env=environment)
    finally:
        control.write_text("quit")
        try:
            # The launcher enforces its five-minute hard deadline and reaps the
            # whole tree on failure. Never kill only its parent with an earlier
            # Python timeout and leave the worker/FFmpeg children behind.
            fixture_result = fixture_process.wait()
        finally:
            server.shutdown()
            server.server_close()
            log.close()
    if browser_result is None or browser_result.returncode or fixture_result:
        raise RuntimeError(f"Browser exit={getattr(browser_result, 'returncode', None)}, "
                           f"isolated fixture exit={fixture_result}; see {output}")
    print("PASS: browser journeys and isolated fixture teardown (no surviving descendants)")


if __name__ == "__main__":
    main()
