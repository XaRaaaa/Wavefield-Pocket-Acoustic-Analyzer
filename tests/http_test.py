"""End-to-end tests for the two Linux input modes and the shared API."""
import contextlib
import gzip
import io
import json
import socket
import struct
import subprocess
import sys
import time
import urllib.error
import urllib.request
import wave

@contextlib.contextmanager
def server(*args):
    global base
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    base = f"http://127.0.0.1:{port}"
    cmd = [sys.argv[1], "--port", str(port), *args]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as proc:
        try:
            for _ in range(120):
                try:
                    request("/api/status")
                    break
                except urllib.error.URLError:
                    assert proc.poll() is None
                    time.sleep(.025)
            else:
                raise AssertionError("Startup timed out")
            yield proc
        finally:
            proc.terminate()
            proc.wait(timeout=5)

def request(path, body=None, code=200, header=True):
    req = urllib.request.Request(base + path, data=None if body is None else body.encode())
    if header:
        req.add_header("X-Wavefield", "1")
    try:
        response = urllib.request.urlopen(req, timeout=4)
    except urllib.error.HTTPError as error:
        response = error
    with response:
        assert response.status == code, (response.status, code, path, body)
        data = response.read()
        assert int(response.headers["Content-Length"]) == len(data)
        if response.headers.get("Content-Encoding") == "gzip":
            data = gzip.decompress(data)
        return json.loads(data) if response.headers.get_content_type() == "application/json" else data

def command(body, **kwargs):
    return request("/api/control", body, **kwargs)

def wait_until(test):
    until = time.monotonic() + 3
    while time.monotonic() < until:
        s = request("/api/status")
        if test(s):
            return s
        time.sleep(.02)
    raise AssertionError(s)

def wav(clip_id):
    file = request(f"/api/clip?id={clip_id}")
    with wave.open(io.BytesIO(file), "rb") as stream:
        assert stream.getframerate() == 16000 and stream.getnchannels() == 1
        assert stream.getsampwidth() == 2 and stream.getnframes() == 96000
        return struct.unpack("<96000h", stream.readframes(96000))

with server():
    page = request("/")
    assert b"<title>Wavefield" in page and b"@inter@" not in page and b"data:font/woff2" in page
    status = request("/api/status")
    assert status["source"] == 2 and status["buffered"] == 96000
    frames = request("/api/frames?after=0")
    first, count, newest = struct.unpack_from("<III", frames)
    assert first == newest - 374 and count == 128 and len(frames) == 12 + count * 656
    assert max(frames[28:540]) > 10
    request("/api/frames?after=-2", code=404)
    request("/api/clip?id=4294967297", code=404)
    command("save", code=403, header=False)
    for invalid in ("trigger=", "trigger=1", "trigger=1,-2", "trigger=1,-61",
                    "trigger=1,-22x", "source=0", "delete=no"):
        command(invalid, code=400)
    one = command("save")["clips"][0]
    assert not one["auto"] and len(set(wav(one["id"]))) > 256
    for i in range(2, 10):
        clips = command("save")["clips"]
        assert clips[0]["id"] == i and len(clips) == min(i, 8)
    request("/api/clip?id=1", code=404)
    assert len(command("delete=3")["clips"]) == 7
    command("delete=3", code=404)
    assert command("source=3")["buffered"] == 0
    command("auto-set", code=409)
    command("save", code=409)
    wait_until(lambda s: s["buffered"] > 3000)
    frames = request("/api/frames?after=0")
    rms, peak, freq = struct.unpack_from("<fff", frames, len(frames) - 656)
    assert abs(freq-1000) < .1 and abs(rms+15) < .1 and abs(peak+12) < .1
    for source in [4, 5, 2]:
        assert command(f"source={source}")["source"] == source
    print("Embedded page, simulator, frames, controls, WAV and eviction passed")

with server("--stdin") as proc:
    command("source=3", code=400)
    proc.stdin.write(bytes(2 * 512 * 130))
    proc.stdin.flush()
    wait_until(lambda s: s["buffered"] == 130 * 512)
    assert command("auto-set")["threshold"] == -60
    command("trigger=1,-18")
    # Offset the impulse from a hop boundary, then supply a bit over two seconds.
    data = bytearray(2 * 512 * 64)
    struct.pack_into("<h", data, 2*379, -28000)
    proc.stdin.write(data)
    proc.stdin.flush()
    status = wait_until(lambda s: len(s["clips"]) == 1)
    clip = status["clips"][0]
    assert clip["auto"] and clip["source"] == 1 and status["waiting"]
    samples = wav(clip["id"])
    assert samples[64000] == -28000 and all(s == 0 for s in samples[:64000])
    proc.stdin.close()
    assert proc.wait(timeout=3) == 0
    print("PCM input, auto-set, trigger timing, download and clean EOF passed")
