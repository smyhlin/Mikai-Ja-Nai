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
from urllib.parse import parse_qs, quote, urlsplit

from source_trace import SourceTrace


TITLES = (
    "Dawn at Sea", "Circuit Garden", "Warm Winter",
    "Stars in Motion", "The Long Journey", "A very long title that should wrap cleanly on a phone",
    "A Licensed Story",
)


def handler(media: Path, trace: SourceTrace | None = None, completion: Path | None = None):
    class Upstream(BaseHTTPRequestHandler):
        def log_message(self, *_args):
            pass

        def json_response(self, payload, status=200):
            body = json.dumps(payload).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def do_POST(self):
            if trace is None or urlsplit(self.path).path != "/__fixture/control":
                self.send_error(404)
                return
            try:
                size = int(self.headers.get("Content-Length", "0"))
                if not 0 < size <= 4096:
                    raise ValueError("invalid request size")
                request = json.loads(self.rfile.read(size))
                if request.get("action") == "begin":
                    payload = trace.begin(str(request["name"]), str(request["source"]), request.get("gated") is True)
                elif request.get("action") == "release":
                    payload = trace.release()
                else:
                    raise ValueError("invalid fixture action")
                self.json_response(payload)
            except (ValueError, KeyError, TypeError):
                self.send_error(400)

        def do_GET(self):
            route = urlsplit(self.path)
            if trace is not None and route.path == "/__fixture/stats":
                self.json_response(trace.snapshot())
                return
            if trace is not None and route.path == "/__fixture/source-info":
                self.json_response(trace.info)
                return
            if trace is not None and route.path == "/source/index.m3u8":
                body = trace.hls.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "application/vnd.apple.mpegurl")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                try:
                    self.wfile.write(body)
                except (BrokenPipeError, ConnectionResetError):
                    pass
                return
            selected_media, media_offset = None, 0
            if route.path == "/fixture.mp4":
                selected_media = media
            elif trace is not None and route.path == "/completion.mp4":
                selected_media = completion
            elif trace is not None and route.path.startswith("/source/"):
                segment = trace.segments.get(route.path.removeprefix("/source/"))
                if segment:
                    selected_media, media_offset = segment
            origin = f"http://127.0.0.1:{self.server.server_port}"
            items = [
                {"ids": {"mikai": f"sample-{n}"},
                 "titles": {"ua": title, "original": "Offline browser fixture"},
                 "year": 2025, "format": "TV",
                 "images": {"poster": {"medium": {"jpg": f"https://fixture.invalid/poster/{n}.svg"}}}}
                for n, title in enumerate(TITLES)
            ]
            mime = "application/json"
            if route.path == "/meta":
                payload = {"ok": True, "result": {
                    "version": "fixture", "formats": ["TV", "MOVIE"],
                    "statuses": ["ONGOING", "FINISHED"], "seasons": ["WINTER", "SPRING", "SUMMER", "FALL"],
                    "animeSortFields": ["title", "year", "rating", "updatedAt"],
                    "sortOrders": ["asc", "desc"], "matchModes": ["any", "all"],
                    "releaseKinds": ["voice", "sub"], "providers": ["direct"],
                    "ageRatings": ["PG-13"], "characterRoles": ["MAIN", "SUPPORTING"],
                    "listStatuses": ["planned", "watching", "completed", "paused", "dropped"]}}
            elif route.path in ("/genres", "/tags"):
                entries = [("Action", "Екшн"), ("Comedy", "Комедія")] if route.path == "/genres" else [("School", "Школа")]
                payload = {"ok": True, "result": [{"name": name, "ua": ua} for name, ua in entries]}
            elif route.path == "/studios":
                payload = {"ok": True, "result": ["Fixture studio"]}
            elif route.path in ("/me/list", "/me/history", "/me/subscriptions", "/me/notifications", "/me/collections", "/me/collections/saved"):
                payload = {"ok": True, "result": [], "page": 1, "pages": 1, "total": 0}
            elif route.path.startswith(("/me/list/", "/me/subscriptions/")):
                payload = {"ok": True, "result": {}}
            elif route.path == "/anime":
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
                    source_url = origin + "/fixture.mp4"
                    active_case = trace.get() if trace is not None else None
                    if active_case:
                        source_url += "?case=" + quote(active_case.name)
                    sources = [{"provider": "direct", "embedUrl": source_url}]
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
            elif selected_media is not None:
                size = selected_media.stat().st_size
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
                self.send_header("Content-Type", "video/mp2t" if selected_media.suffix == ".ts" else "video/mp4")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Content-Length", str(end - begin + 1))
                if requested:
                    self.send_header("Content-Range", f"bytes {begin}-{end}/{size}")
                self.end_headers()
                observation = trace.get() if trace is not None else None
                if observation:
                    observation.opened()
                try:
                    with selected_media.open("rb") as stream:
                        stream.seek(begin)
                        position = begin
                        while position <= end:
                            available = end + 1
                            if observation:
                                available = observation.permit(media_offset + position, media_offset + available) - media_offset
                            chunk = stream.read(min(32768, available - position))
                            if not chunk:
                                break
                            if observation:
                                observation.throttle(len(chunk))
                            self.wfile.write(chunk)
                            if observation:
                                observation.sent(media_offset + position, media_offset + position + len(chunk))
                            position += len(chunk)
                except (BrokenPipeError, ConnectionResetError):
                    pass
                finally:
                    if observation:
                        observation.closed()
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
        report = None
        if path.exists():
            try:
                report = json.loads(path.read_text())
            except (ValueError, OSError):
                pass
        if report and report.get("setupError"):
            raise RuntimeError(f"Qt fixture setup failed at {report.get('setupStage', 'unknown stage')}: "
                               f"{report['setupError']}")
        if process.poll() is not None:
            raise RuntimeError(f"Qt fixture exited with {process.returncode}; inspect fixture.log")
        if report and report.get("url"):
            return report
        time.sleep(0.05)
    raise RuntimeError("Qt fixture did not publish a LAN origin within 30 seconds")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--chrome", required=True, help="Path to an installed Chromium/Chrome executable")
    parser.add_argument("--media", type=Path, help="Optional existing 45-second H.264/AAC fixture")
    parser.add_argument("--processing-ui", action="store_true",
                        help="Also test processing controls/recovery with explicit mock API states")
    parser.add_argument("--gpu-store", type=Path,
                        help="Explicit marker-guarded isolated native store prepared for the GPU matrix")
    parser.add_argument("--gpu-only", action="store_true",
                        help="Debug the GPU matrix only; explicitly skip the ordinary browser journeys")
    parser.add_argument("--gpu-case", help="Run one native matrix case, seek-restart, fractional-rife-5-to-2-completion, "
                        "or cold-cancellation-retry as an explicitly partial smoke proof")
    args = parser.parse_args()
    if args.gpu_only and not args.gpu_store:
        parser.error("--gpu-only requires --gpu-store")
    if args.gpu_case and not args.gpu_store:
        parser.error("--gpu-case requires --gpu-store")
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
    trace = None
    completion_media = None
    if args.gpu_store:
        if os.name != "posix":
            raise RuntimeError("The GPU fixture's per-job /proc cleanup proof currently requires Linux")
        completion_media = output / "completion.mp4"
        subprocess.run([
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(media),
            "-t", "6", "-map", "0:v:0", "-map", "0:a:0?", "-c", "copy",
            "-movflags", "+faststart", str(completion_media),
        ], check=True, timeout=30)
        hls_directory = output / "source-hls"
        hls_directory.mkdir(exist_ok=True)
        hls = hls_directory / "index.m3u8"
        subprocess.run([
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(media),
            "-map", "0:v:0", "-map", "0:a:0?", "-c", "copy",
            "-hls_time", "2", "-hls_playlist_type", "vod",
            "-hls_segment_filename", str(hls_directory / "segment-%03d.ts"), str(hls),
        ], check=True, timeout=30)
        trace = SourceTrace(media, completion_media, hls)
        main_source = trace.info["main"]
        if (main_source["width"], main_source["height"], main_source["fpsNumerator"],
                main_source["fpsDenominator"]) != (640, 480, 24, 1) or main_source["duration"] < 40:
            raise RuntimeError("GPU matrix requires the generated 640x480/24 fps source of at least 40 seconds")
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
    processing_command = list(browser_command)
    gpu_command = list(browser_command)
    server = ThreadingHTTPServer(("127.0.0.1", 0), handler(media, trace, completion_media))
    upstream = f"http://127.0.0.1:{server.server_port}"
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    command.extend(["--launcher-timeout-ms", "3300000" if args.gpu_store else "300000",
                    upstream, str(report), str(control)])
    if args.gpu_store:
        command.extend(["--gpu-store", str(args.gpu_store.resolve())])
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
    gpu_result = None
    try:
        state = wait_report(report, fixture_process)
        # Node can be interrupted before its finally block closes Chromium.
        # The existing Linux subreaper / Windows job launcher owns that complete
        # tree as well, so a browser failure cannot strand descendant processes.
        browser_command.extend([
            "--launcher-timeout-ms", "240000", str(Path(__file__).with_name("browser.cjs").resolve()),
            state["url"], str(output), str(Path(args.chrome).resolve()), upstream,
        ])
        if args.gpu_only:
            print("SKIP: ordinary browser journeys (--gpu-only debugging run)", flush=True)
        else:
            browser_result = subprocess.run(browser_command, env=environment)
        if args.gpu_store and (args.gpu_only or browser_result.returncode == 0):
            gpu_output = output / "gpu"
            gpu_output.mkdir(exist_ok=True)
            state = wait_report(report, fixture_process)
            gpu_command.extend([
                "--launcher-timeout-ms", "3000000", str(Path(__file__).with_name("gpu.cjs").resolve()),
                state["url"], str(gpu_output), str(Path(args.chrome).resolve()), upstream, str(report),
            ])
            if args.gpu_case:
                gpu_command.append(args.gpu_case)
            gpu_result = subprocess.run(gpu_command, env=environment)
    finally:
        if trace is not None:
            trace.release()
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
    summary = {
        "baseBrowser": {"status": "skipped" if args.gpu_only else
                        "passed" if browser_result and browser_result.returncode == 0 else "failed",
                        "exit": getattr(browser_result, "returncode", None)},
        "gpu": {"status": "not-requested" if not args.gpu_store else
                "passed" if gpu_result and gpu_result.returncode == 0 else "failed",
                "exit": getattr(gpu_result, "returncode", None),
                "scope": "native-seek-restart-smoke" if args.gpu_case == "seek-restart" else
                         "cold-cancellation-smoke" if args.gpu_case == "cold-cancellation-retry" else
                         "single-completion-smoke" if args.gpu_case == "fractional-rife-5-to-2-completion" else
                         "single-case-smoke" if args.gpu_case else "full-matrix",
                "selectedCase": args.gpu_case},
        "fixtureExit": fixture_result,
    }
    (output / "runner.json").write_text(json.dumps(summary, indent=2) + "\n")
    if ((not args.gpu_only and (browser_result is None or browser_result.returncode)) or fixture_result or
            (args.gpu_store and (gpu_result is None or gpu_result.returncode))):
        raise RuntimeError(f"Browser exit={getattr(browser_result, 'returncode', None)}, "
                           f"GPU exit={getattr(gpu_result, 'returncode', None)}, "
                           f"isolated fixture exit={fixture_result}; see {output}")
    gpu_label = ("GPU native seek-restart smoke" if args.gpu_case == "seek-restart" else
                 "GPU cold-cancellation smoke" if args.gpu_case == "cold-cancellation-retry" else
                 "GPU completion smoke" if args.gpu_case == "fractional-rife-5-to-2-completion" else
                 "GPU single-case smoke" if args.gpu_case else "GPU matrix")
    print("PASS: " + (gpu_label if args.gpu_only else "browser journeys") +
          " and isolated fixture teardown (no surviving descendants)")
    if args.processing_ui:
        processing_output = output / "processing-ui"
        processing_output.mkdir(exist_ok=True)
        processing_command.extend([
            "--launcher-timeout-ms", "120000", str(Path(__file__).with_name("processing.cjs").resolve()),
            str(Path(__file__).resolve().parents[3]), str(processing_output),
            str(Path(args.chrome).resolve()), str(media),
        ])
        subprocess.run(processing_command, env=environment, check=True)
        print("PASS: processing UI contracts and supervised browser teardown")


if __name__ == "__main__":
    main()
