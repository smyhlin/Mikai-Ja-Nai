"""The Qt sender exchanges newline-delimited JSON with this optional helper."""

import json
import logging
import math
import os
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


def load_timeout():
    raw = os.environ.get("MIKAI_CAST_LOAD_TIMEOUT", "30")
    try:
        value = float(raw)
    except ValueError:
        return 30.0
    return max(1.0, value) if math.isfinite(value) else 30.0


def run():
    logging.getLogger("pychromecast").setLevel(logging.CRITICAL)
    devices = {}
    lock = Lock()
    selected = None
    media_url = None
    pending = None

    def discovered(uuid, _service):
        info = browser.devices.get(uuid)
        # Third-party Chromecast Built-in TVs (e.g. LG webOS) leave cast_type
        # as None because pychromecast only maps Google-branded model names.
        if info is None or info.cast_type not in (CAST_TYPE_CHROMECAST, None):
            with lock:
                devices.pop(str(uuid), None)
            return
        with lock:
            devices[str(uuid)] = info

    def removed(uuid, _service, _cast_info):
        with lock:
            devices.pop(str(uuid), None)

    def owns_media():
        return (selected is not None and media_url is not None
                and selected.media_controller.status.content_id == media_url)

    def stop():
        nonlocal selected, media_url, pending
        if pending is not None:
            pending.set()
            pending = None
        device = selected
        try:
            if owns_media():
                device.media_controller.stop()
        finally:
            selected = None
            media_url = None
            if device is not None:
                try:
                    device.disconnect(timeout=0)
                except TimeoutError:
                    pass

    def status():
        if not owns_media():
            return {"active": False}
        state = selected.media_controller.status
        return {"active": state.player_state in {"PLAYING", "PAUSED", "BUFFERING"},
                "state": state.player_state, "idle_reason": state.idle_reason,
                "position": seconds(state.adjusted_current_time or 0),
                "duration": seconds(state.duration or 0)}

    def load(info, command, cancelled):
        nonlocal selected, media_url, pending
        device = None
        connected = False
        registered = False
        try:
            device = pychromecast.get_chromecast_from_cast_info(info, zconf, tries=2, timeout=4)
            device.wait(timeout=7)
            connected = True
            with lock:
                if cancelled.is_set():
                    return
                selected = device
                registered = True
                media_url = command["url"]
                streaming = command.get("streaming", False)
                device.media_controller.play_media(
                    media_url, "application/vnd.apple.mpegurl" if streaming else "video/mp4",
                    title=command["title"], current_time=seconds(command["position"]),
                    stream_type="LIVE" if streaming else "BUFFERED")
            deadline = monotonic() + load_timeout()
            buffering_announced = False
            while not cancelled.is_set():
                with lock:
                    if cancelled.is_set():
                        return
                    state = status()
                    if state.get("state") == "PLAYING":
                        pending = None
                        send("loaded", **{k: v for k, v in state.items() if k != "idle_reason"})
                        return
                    if (state.get("state") == "IDLE"
                            and state.get("idle_reason") in {"ERROR", "CANCELLED", "INTERRUPTED"}):
                        try:
                            stop()
                        finally:
                            send("error", code="mediaRejected")
                        return
                    if state.get("state") == "BUFFERING" and not buffering_announced:
                        send("buffering")
                        buffering_announced = True
                    if monotonic() >= deadline:
                        stop()
                        send("error", code="mediaRejected")
                        return
                cancelled.wait(0.1)
        except Exception:
            with lock:
                if not cancelled.is_set():
                    if not connected and devices.get(command["device"]) is info:
                        devices.pop(command["device"], None)
                    stop()
                    send("error", code="requestFailed" if connected else "deviceMissing")
        finally:
            if not registered and device is not None:
                try:
                    device.disconnect(timeout=0)
                except TimeoutError:
                    pass

    zconf = Zeroconf(interfaces=[sys.argv[1]], ip_version=IPVersion.V4Only)
    listener = pychromecast.SimpleCastListener(discovered, removed, discovered)
    browser = pychromecast.CastBrowser(listener, zconf)
    browser.start_discovery()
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
                        result = [{"id": key, "name": cast.friendly_name or cast.model_name}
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
                            s = status()
                            s.pop("idle_reason", None)
                            send("status", **s)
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
                                resume_state = (
                                    "PAUSE" if mc.status.player_state == "PAUSED" else "PLAY"
                                )
                                mc.seek(seconds(command["position"]), resume_state=resume_state)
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
