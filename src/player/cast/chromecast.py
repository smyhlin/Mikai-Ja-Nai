"""The Qt sender exchanges newline-delimited JSON with this optional helper."""

import json
import logging
import math
import sys
from threading import Event, Lock, Thread
from time import monotonic

import pychromecast
from pychromecast.const import CAST_TYPE_CHROMECAST
from zeroconf import IPVersion, Zeroconf


output_lock = Lock()


def send(event, **payload):
    with output_lock:
        print(json.dumps({"event": event, **payload}, allow_nan=False), flush=True)


def seconds(value):
    value = float(value)
    return max(0.0, value) if math.isfinite(value) else 0.0


def run():
    logging.getLogger("pychromecast").setLevel(logging.CRITICAL)
    devices = {}
    lock = Lock()
    selected = None
    media_url = None
    pending = None

    def discovered(device):
        if device.cast_type != CAST_TYPE_CHROMECAST:
            device.disconnect(timeout=0)
            return
        with lock:
            devices[str(device.uuid)] = device

    def owns_media():
        return (selected is not None and media_url is not None
                and selected.media_controller.status.content_id == media_url)

    def stop():
        nonlocal selected, media_url, pending
        if pending is not None:
            pending.set()
            pending = None
        if owns_media():
            selected.media_controller.stop()
        selected = None
        media_url = None

    def status():
        if not owns_media():
            return {"active": False}
        state = selected.media_controller.status
        return {"active": state.player_state in {"PLAYING", "PAUSED", "BUFFERING"},
                "state": state.player_state, "position": seconds(state.adjusted_current_time or 0),
                "duration": seconds(state.duration or 0)}

    def load(device, command, cancelled):
        nonlocal selected, media_url, pending
        try:
            device.wait(timeout=7)
            with lock:
                if cancelled.is_set():
                    return
                selected = device
                media_url = command["url"]
                streaming = command.get("streaming", False)
                device.media_controller.play_media(
                    media_url, "application/vnd.apple.mpegurl" if streaming else "video/mp4",
                    title=command["title"], current_time=seconds(command["position"]),
                    stream_type="LIVE" if streaming else "BUFFERED")
            deadline = monotonic() + 10
            while not cancelled.is_set():
                with lock:
                    if cancelled.is_set():
                        return
                    state = status()
                    if state["active"]:
                        pending = None
                        send("loaded", **state)
                        return
                    if monotonic() >= deadline:
                        stop()
                        send("error", code="mediaRejected")
                        return
                cancelled.wait(0.1)
        except Exception:
            with lock:
                if not cancelled.is_set():
                    stop()
                    send("error", code="requestFailed")

    zconf = Zeroconf(interfaces=[sys.argv[1]], ip_version=IPVersion.V4Only)
    browser = pychromecast.get_chromecasts(blocking=False, callback=discovered, timeout=4,
                                        tries=2, zeroconf_instance=zconf)
    send("ready")
    try:
        for line in sys.stdin:
            command = json.loads(line)
            action = command["action"]
            try:
                if action == "quit":
                    break
                if action == "devices":
                    with lock:
                        result = [{"id": key, "name": cast.name or cast.model_name}
                                  for key, cast in devices.items()]
                    send("devices", devices=sorted(result, key=lambda item: item["name"].casefold()))
                else:
                    with lock:
                        if action == "load":
                            stop()
                            device = devices.get(command["device"])
                            if device is None:
                                send("error", code="deviceMissing")
                                continue
                            pending = Event()
                            Thread(target=load, args=(device, command, pending), daemon=True).start()
                        elif action == "status":
                            send("status", **status())
                        elif action == "stop":
                            stop()
                            send("status", active=False)
                        elif owns_media():
                            mc = selected.media_controller
                            if action == "pause":
                                mc.pause()
                            elif action == "play":
                                mc.play()
                            elif action == "seek":
                                mc.seek(seconds(command["position"]))
                        else:
                            send("status", active=False)
            except Exception:
                send("error", code="requestFailed")
    finally:
        try:
            with lock:
                stop()
        finally:
            browser.stop_discovery()
            zconf.close()


if __name__ == "__main__":
    run()
