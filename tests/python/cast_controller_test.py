"""Exercise the shipped Chromecast helper without opening a real receiver."""

from pathlib import Path
import json
import os
import subprocess
import sys
from queue import Empty, Queue
from threading import Thread
from time import monotonic
from tempfile import TemporaryDirectory

FAKE_CAST = """from types import SimpleNamespace
from time import sleep
from uuid import UUID

class Browser:
    def stop_discovery(self):
        pass

class Player:
    status = SimpleNamespace(content_id=None, player_state='IDLE',
                             adjusted_current_time=0, duration=120)

    def play_media(self, url, content_type, *, title, current_time, stream_type):
        assert (content_type, stream_type) in {('video/mp4', 'BUFFERED'), ('application/vnd.apple.mpegurl', 'LIVE')}
        assert title == 'Fixture'
        self.status.content_id = url
        self.status.adjusted_current_time = current_time
        self.status.player_state = 'PLAYING'

    def pause(self):
        self.status.player_state = 'PAUSED'

    def play(self):
        self.status.player_state = 'PLAYING'

    def seek(self, position):
        self.status.adjusted_current_time = position

    def stop(self):
        self.status.content_id = None
        self.status.player_state = 'IDLE'

class Device:
    uuid = UUID('00000000-0000-4000-8000-000000000001')
    cast_type = 'cast'
    model_name = 'Fixture model'
    name = 'Fixture TV'
    media_controller = Player()

    def wait(self, timeout):
        assert timeout == 7
        if self.name == 'Slow TV':
            sleep(1.2)

def get_chromecasts(*, blocking, callback, timeout, tries, zeroconf_instance):
    assert not blocking and timeout == 4 and tries == 2
    callback(Device())
    slow = Device()
    slow.uuid = UUID('00000000-0000-4000-8000-000000000002')
    slow.name = 'Slow TV'
    callback(slow)
    return Browser()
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
        command_line = [sys.executable, "-u", helper, "127.0.0.1"]
        with subprocess.Popen(command_line, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              env={**os.environ, "PYTHONPATH": scratch}, text=True) as process:
            events = Queue()

            def read_events():
                for line in process.stdout:
                    events.put(json.loads(line))

            reader = Thread(target=read_events, daemon=True)
            reader.start()

            def check(event, **data):
                actual = events.get(timeout=5)
                assert actual == {"event": event, **data}, actual

            def send(action, **data):
                process.stdin.write(json.dumps({"action": action, **data}) + "\n")
                process.stdin.flush()

            def load(device=uuid, position=8.25, streaming=False):
                ext = "m3u8" if streaming else "mp4"
                send("load", device=device, url=f"http://127.0.0.1/fixture/media.{ext}",
                     title="Fixture", position=position, streaming=streaming)

            try:
                check("ready")
                send("devices")
                check("devices", devices=[{"id": uuid, "name": "Fixture TV"},
                                          {"id": slow_uuid, "name": "Slow TV"}])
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
                send("quit")
                assert process.wait(timeout=3) == 0
                reader.join(timeout=1)
            finally:
                if process.poll() is None:
                    process.kill()



if __name__ == "__main__":
    main(sys.argv[1])
