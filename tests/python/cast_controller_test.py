"""Exercise the shipped Chromecast helper without opening a real receiver."""

from pathlib import Path
import json
import os
import subprocess
import sys
from queue import Empty, Queue
from threading import Thread
from time import monotonic, sleep
from tempfile import TemporaryDirectory

FAKE_CAST = """from pathlib import Path
from threading import Event, Thread, Timer
from types import SimpleNamespace
from time import sleep
from uuid import UUID

control = Path(__file__).parent.parent / "discovery"
ack = control.with_suffix(".ack")

class SimpleCastListener:
    def __init__(self, add, remove, update):
        self.add, self.remove, self.update = add, remove, update

class CastBrowser:
    def __init__(self, listener, zeroconf):
        self.devices = {}
        self.listener = listener
        self.stopping = Event()

    def start_discovery(self):
        self.slow = Device()
        self.slow.uuid = UUID('00000000-0000-4000-8000-000000000002')
        self.slow.friendly_name = 'Slow TV'
        self.third_party = Device()
        self.third_party.uuid = UUID('00000000-0000-4000-8000-000000000003')
        self.third_party.cast_type = None
        self.third_party.friendly_name = 'Third-party TV'
        audio = Device()
        audio.uuid = UUID('00000000-0000-4000-8000-000000000004')
        audio.cast_type = 'audio'
        audio.friendly_name = 'Kitchen Speaker'
        group = Device()
        group.uuid = UUID('00000000-0000-4000-8000-000000000005')
        group.cast_type = 'group'
        group.friendly_name = 'Home Group'
        for device in (Device(), self.slow, self.third_party, audio, group):
            self.devices[device.uuid] = device
            self.listener.add(device.uuid, 'fake')
        self.thread = Thread(target=self.monitor, daemon=True)
        self.thread.start()

    def monitor(self):
        previous = ""
        while not self.stopping.wait(.02):
            mode = control.read_text() if control.exists() else ""
            if not mode or mode == previous:
                continue
            previous = mode
            if mode == "remove":
                self.devices.pop(self.slow.uuid, None)
                self.listener.remove(self.slow.uuid, 'fake', self.slow)
            elif mode == "return":
                self.devices[self.slow.uuid] = self.slow
                self.listener.add(self.slow.uuid, 'fake')
            elif mode == "reclassify_audio":
                reclassified = Device()
                reclassified.uuid = self.third_party.uuid
                reclassified.cast_type = 'audio'
                reclassified.friendly_name = self.third_party.friendly_name
                self.devices[reclassified.uuid] = reclassified
                self.listener.update(reclassified.uuid, 'fake')
            elif mode == "reclassify_video":
                self.devices[self.third_party.uuid] = self.third_party
                self.listener.update(self.third_party.uuid, 'fake')
            ack.write_text(mode)

    def stop_discovery(self):
        self.stopping.set()
        self.thread.join()

class Player:
    def __init__(self):
        self.status = SimpleNamespace(content_id=None, player_state='IDLE', idle_reason=None,
                                      adjusted_current_time=0, duration=120)

    def play_media(self, url, content_type, *, title, current_time, stream_type):
        assert (content_type, stream_type) in {('video/mp4', 'BUFFERED'), ('application/vnd.apple.mpegurl', 'LIVE')}
        assert title == 'Fixture'
        self.status.content_id = url
        self.status.adjusted_current_time = current_time
        self.status.idle_reason = None
        if current_time == 16:
            self.status.player_state = 'IDLE'
            self.status.idle_reason = 'ERROR'
            return
        self.status.player_state = 'BUFFERING' if current_time in (14, 15) else 'PLAYING'
        if current_time == 14:
            frame = Timer(.35, self.play)
            frame.daemon = True
            frame.start()

    def pause(self):
        self.status.player_state = 'PAUSED'

    def play(self):
        self.status.player_state = 'PLAYING'

    def seek(self, position, resume_state=None):
        if self.status.player_state == 'PAUSED':
            assert resume_state == 'PAUSE', resume_state
        self.status.adjusted_current_time = position

    def stop(self):
        self.status.content_id = None
        self.status.player_state = 'IDLE'

class Device:
    uuid = UUID('00000000-0000-4000-8000-000000000001')
    cast_type = 'cast'
    model_name = 'Fixture model'
    friendly_name = 'Fixture TV'

    def __init__(self):
        self.media_controller = Player()

    def wait(self, timeout):
        assert timeout == 7
        if self.friendly_name == 'Slow TV':
            sleep(1.2)

    def disconnect(self, timeout):
        assert timeout == 0

def get_chromecast_from_cast_info(info, zeroconf, *, timeout, tries):
    assert timeout == 4 and tries == 2
    return info
"""

FAKE_ZEROCONF = """class IPVersion:
    V4Only = 1

class Zeroconf:
    def __init__(self, *, interfaces, ip_version):
        assert interfaces == ['127.0.0.1'] and ip_version == 1

    def close(self):
        pass
"""


def main(helper):
    with TemporaryDirectory() as scratch:
        root = Path(scratch)
        cast = root / "pychromecast"
        cast.mkdir()
        (cast / "__init__.py").write_text(FAKE_CAST, encoding="utf-8")
        (cast / "const.py").write_text("CAST_TYPE_CHROMECAST = 'cast'\n", encoding="utf-8")
        (root / "zeroconf.py").write_text(FAKE_ZEROCONF, encoding="utf-8")
        uuid = "00000000-0000-4000-8000-000000000001"
        slow_uuid = uuid[:-1] + "2"
        third_party_uuid = uuid[:-1] + "3"
        command_line = [sys.executable, "-u", helper, "127.0.0.1"]
        with subprocess.Popen(command_line, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              env={**os.environ, "PYTHONPATH": scratch, "MIKAI_CAST_LOAD_TIMEOUT": "2"}, text=True) as process:
            events = Queue()

            def read_events():
                for line in process.stdout:
                    events.put(json.loads(line))

            reader = Thread(target=read_events, daemon=True)
            reader.start()

            def check(event, timeout=5, **data):
                actual = events.get(timeout=timeout)
                assert actual == {"event": event, **data}, actual

            def send(action, **data):
                process.stdin.write(json.dumps({"action": action, **data}) + "\n")
                process.stdin.flush()

            def load(device=uuid, position=8.25, streaming=False):
                ext = "m3u8" if streaming else "mp4"
                send("load", device=device, url=f"http://127.0.0.1/fixture/media.{ext}",
                     title="Fixture", position=position, streaming=streaming)

            def discovery(mode):
                (root / "discovery").write_text(mode)
                end = monotonic() + 3
                confirmation = root / "discovery.ack"
                while monotonic() < end:
                    if confirmation.exists() and confirmation.read_text() == mode:
                        return
                    sleep(.02)
                raise AssertionError(f"No discovery notification for {mode}")

            try:
                check("ready")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": slow_uuid, "name": "Slow TV"},
                                          {"id": third_party_uuid, "name": "Third-party TV"}])
                discovery("remove")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": third_party_uuid, "name": "Third-party TV"}])
                load(slow_uuid)
                check("error", code="deviceMissing")
                discovery("return")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": slow_uuid, "name": "Slow TV"},
                                          {"id": third_party_uuid, "name": "Third-party TV"}])
                discovery("reclassify_audio")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": slow_uuid, "name": "Slow TV"}])
                load(third_party_uuid)
                check("error", code="deviceMissing")
                discovery("reclassify_video")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": slow_uuid, "name": "Slow TV"},
                                          {"id": third_party_uuid, "name": "Third-party TV"}])
                send("load", device="missing")
                check("error", code="deviceMissing")
                load()
                check("loaded", active=True, state="PLAYING", position=8.25, duration=120)
                send("pause")
                send("seek", position=37.5)
                send("status")
                check("status", active=True, state="PAUSED", position=37.5, duration=120)
                send("play")
                send("status")
                check("status", active=True, state="PLAYING", position=37.5, duration=120)
                send("stop")
                check("status", active=False)

                load(slow_uuid)
                send("status")
                check("status", active=False)
                start = monotonic()
                send("stop")
                check("status", active=False)
                assert monotonic() - start < 1.0
                load(position=0, streaming=True)
                check("loaded", active=True, state="PLAYING", position=0, duration=120)
                try:
                    late = events.get(timeout=1.5)
                except Empty:
                    pass
                else:
                    raise AssertionError(f"retired load emitted {late}")
                load(position=14)
                check("buffering")
                check("loaded", active=True, state="PLAYING", position=14, duration=120)
                load(position=15)
                check("buffering")
                check("error", timeout=5, code="mediaRejected")
                load(position=16)
                check("error", timeout=1, code="mediaRejected")
                send("quit")
                assert process.wait(timeout=3) == 0
                reader.join(timeout=1)
            finally:
                if process.poll() is None:
                    process.kill()



if __name__ == "__main__":
    main(sys.argv[1])
