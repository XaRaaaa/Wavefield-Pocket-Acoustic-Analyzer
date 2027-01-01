# Wavefield

Wavefield analyzes 16 kHz mono audio in blocks of 512 samples. Each block adds 32 ms of sound to the previous block, giving the FFT a 64 ms window.

Run `make check` with a C++17 compiler to compare the frequency and level estimates against four known tones.

The recorder keeps the last six seconds in a ring buffer. Automatic capture waits two seconds after a loud sample, so the event lands at exactly four seconds in the WAV file. There are eight clip slots.

For a repeatable test of the trigger, `make check` also feeds the recorder 20 seconds of motor noise and impacts. At −10 dBFS, three impacts should produce clips after the buffer warms up.

`make check` also packs the charts and clip player into a single gzip asset with Python 3. This keeps the page usable on the device’s own Wi-Fi network, even without internet access. [Inter](web/Inter-OFL.txt) is bundled locally.

## Try it on Linux

Run `make demo` and open [localhost on port 3000](http://127.0.0.1:3000/). Use `./build/wavefield --stdin` for raw audio from a microphone. The expected format is 16 kHz, mono, signed 16-bit little-endian PCM. Run `make browser` with Playwright and Chromium installed to exercise the controls.
