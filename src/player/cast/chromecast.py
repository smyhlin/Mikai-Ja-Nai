"""The Qt sender exchanges newline-delimited JSON with this optional helper."""

import json
import logging
import math
import sys
from threading import Lock
from time import monotonic, sleep

import pychromecast
from pychromecast.const import CAST_TYPE_CHROMECAST
from zeroconf import IPVersion, Zeroconf


def send(event, **payload):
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
        nonlocal selected, media_url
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
                elif action == "load":
                    stop()
                    with lock:
                        selected = devices.get(command["device"])
                    if selected is None:
                        send("error", code="deviceMissing")
                        continue
                    selected.wait(timeout=7)
                    media_url = command["url"]
                    mc = selected.media_controller
                    streaming = command.get("streaming", False)
                    content_type = "application/vnd.apple.mpegurl" if streaming else "video/mp4"
                    mc.play_media(media_url, content_type, title=command["title"],
                                  current_time=seconds(command["position"]),
                                  stream_type="LIVE" if streaming else "BUFFERED")
                    deadline = monotonic() + 10
                    while monotonic() < deadline and not status()["active"]:
                        sleep(0.1)
                    if status()["active"]:
                        send("loaded", **status())
                    else:
                        stop()
                        send("error", code="mediaRejected")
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
                if action == "load":
                    stop()
                send("error", code="requestFailed")
    finally:
        try:
            stop()
        finally:
            browser.stop_discovery()
            zconf.close()


if __name__ == "__main__":
    run()
