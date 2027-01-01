"""Optional browser smoke test. Launches a private instance of the simulator."""
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import time
import urllib.request
import wave

from playwright.sync_api import sync_playwright

def check(port):
    url = f"http://127.0.0.1:{port}/"
    for _ in range(120):
        try:
            with urllib.request.urlopen(url + "api/status", timeout=2):
                break
        except OSError:
            time.sleep(.025)
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=shutil.which("chromium"))
        page = browser.new_page(viewport={"width": 1440, "height": 900})
        errors = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.goto(url)
        page.wait_for_function("historyColumns.length === 375")
        page.locator("#pause").click()
        seq = page.evaluate("after")
        page.wait_for_timeout(350)
        assert page.evaluate("after") == seq
        page.locator("#hold").check()
        page.select_option("#span", "3")
        page.locator("#expand").click()
        page.locator("#spectrogram").hover()
        page.wait_for_selector(".tip:not([hidden])")
        page.keyboard.press("Escape")
        assert not page.locator("#waterfall.enlarged").count()
        page.locator("#pause").click()
        page.wait_for_function(f"after > {seq}")
        page.locator("#autoSet").click()
        page.wait_for_function("document.querySelector('#toast').textContent.includes('Threshold set')")
        page.locator("#monitor .save").click()
        page.locator("#tabClips").click()
        page.wait_for_selector(".clip .play:enabled")
        page.locator(".play").click()
        page.wait_for_function("playing && playing.audio.currentTime > 0.1")
        with page.expect_download() as event:
            page.locator(".download").click()
        with wave.open(str(event.value.path())) as wav:
            assert wav.getnframes() == 96000 and wav.getframerate() == 16000
        page.set_viewport_size({"width": 390, "height": 844})
        page.locator(".remove").click()
        page.locator("#delete").click()
        page.wait_for_selector("#empty")
        page.locator("#tabMonitor").click()
        for width in (320, 360, 390, 610, 768, 960, 1024, 1280, 1440):
            page.set_viewport_size({"width": width, "height": 820})
            assert page.evaluate("document.body.scrollWidth <= innerWidth"), width
            assert page.evaluate("""[...document.querySelectorAll('.panel:not(.empty)')]
                .every(p => p.scrollHeight <= p.clientHeight + 1)"""), width
        # Set the exact threshold independently of the ambient auto-set result.
        page.locator("#threshold").focus()
        page.keyboard.press("Home")
        page.wait_for_function("statusData.threshold === -60")
        page.select_option("#source", "3")
        page.wait_for_function("statusData.source === 3 && latest?.freq === 1000")
        page.locator("#arm").check()
        page.wait_for_function("statusData.clips.length === 1 && statusData.clips[0].auto")
        page.locator("#arm").uncheck()
        page.locator("#about").click()
        page.wait_for_selector("#info[open]")
        assert not errors, errors
        browser.close()
        print("Chromium controls, playback, download, responsive layout and auto trigger passed")

if __name__ == "__main__":
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    path = Path(sys.argv[1] if len(sys.argv) > 1 else "build/wavefield").resolve()
    with subprocess.Popen([path, "--port", str(port)]) as process:
        try:
            check(port)
        finally:
            process.terminate()
