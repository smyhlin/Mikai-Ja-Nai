"""Exercise the shipped Chromecast helper without opening a real receiver."""

from pathlib import Path
import json
import os
import subprocess
import sys
from tempfile import TemporaryDirectory

FAKE_CAST = """from types import SimpleNamespace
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

def get_chromecasts(*, blocking, callback, timeout, tries, zeroconf_instance):
    assert not blocking and timeout == 4 and tries == 2
    callback(Device())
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
        inputs = [
            {"action": "devices"},
            {"action": "load", "device": "missing"},
            {"action": "load", "device": uuid, "position": 8.25,
             "url": "http://127.0.0.1/watch/fixture/media.mp4", "title": "Fixture"},
            {"action": "pause"},
            {"action": "seek", "position": 37.5},
            {"action": "status"},
            {"action": "play"},
            {"action": "status"},
            {"action": "stop"},
            {"action": "load", "device": uuid, "position": 0.0, "streaming": True,
             "url": "http://127.0.0.1/watch/fixture/media.m3u8", "title": "Fixture"},
            {"action": "quit"},
        ]
        result = subprocess.run([sys.executable, "-u", helper, "127.0.0.1"],
                                input="".join(json.dumps(item) + "\n" for item in inputs),
                                env={**os.environ, "PYTHONPATH": scratch}, timeout=12,
                                capture_output=True, check=True, text=True)
        actual = [json.loads(line) for line in result.stdout.splitlines()]
        assert actual == [
            {"event": "ready"},
            {"event": "devices", "devices": [{"id": uuid, "name": "Fixture TV"}]},
            {"event": "error", "code": "deviceMissing"},
            {"event": "loaded", "active": True, "state": "PLAYING", "position": 8.25, "duration": 120},
            {"event": "status", "active": True, "state": "PAUSED", "position": 37.5, "duration": 120},
            {"event": "status", "active": True, "state": "PLAYING", "position": 37.5, "duration": 120},
            {"event": "status", "active": False},
            {"event": "loaded", "active": True, "state": "PLAYING", "position": 0, "duration": 120},
        ], actual


if __name__ == "__main__":
    main(sys.argv[1])
