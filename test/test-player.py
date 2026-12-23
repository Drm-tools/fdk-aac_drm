"""Loopback smoke test. Run in a CMake build with BUILD_PROGRAMS and BUILD_PLAYER."""
from array import array
from http.server import BaseHTTPRequestHandler, HTTPServer
from math import pi, sin
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from threading import Thread
import wave


class Station(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path not in streams:
            return self.send_error(404)
        mime, data = streams[self.path]
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.end_headers()
        # A listener connects in the middle of the first frame.
        for start in range(19, len(data), 317):
            self.wfile.write(data[start:start + 317])


def check_audio(raw):
    pcm = array("h", raw)
    assert len(pcm) >= 2 * 48000 * 2, len(pcm)
    for channel, frequency in enumerate((440, 880)):
        signal = pcm[96000 + channel:192000:2]
        crossings = sum(a < 0 <= b for a, b in zip(signal, signal[1:]))
        assert abs(crossings - frequency) < 10, crossings


with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    wav = path / "tone.wav"
    pcm = array("h", (int(5000 * sin(2 * pi * freq * i / 48000))
                      for i in range(48000 * 5) for freq in (440, 880)))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(str(wav), "wb") as w:
        w.setparams((2, 2, 48000, 0, "NONE", "NONE"))
        w.writeframes(pcm.tobytes())

    streams = {}
    for mime, encoder in (("audio/usac", ["./xhe-aac-enc", "-l", "-23"]),
                          ("audio/aacp", ["./aac-enc", "-t", "5"])):
        output = path / "audio"
        subprocess.run(encoder + ["-r", "32000", wav, output], check=True, timeout=30)
        streams["/" + mime] = mime, output.read_bytes()

    with HTTPServer(("127.0.0.1", 0), Station) as http:
        Thread(target=http.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{http.server_port}"
        try:
            for endpoint in streams:
                check_audio(subprocess.check_output(
                    ["./aac-play", "--pcm", base + endpoint], timeout=15))
            subprocess.run(["./aac-play", base + "/audio/usac"], check=True,
                           env=dict(os.environ, SDL_AUDIODRIVER="dummy"), timeout=15)
            assert subprocess.run(["./aac-play", base + "/missing"], timeout=5).returncode
        finally:
            http.shutdown()
