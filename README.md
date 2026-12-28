# Wavefield

Wavefield analyzes 16 kHz mono audio in blocks of 512 samples. Each block adds 32 ms of sound to the previous block, giving the FFT a 64 ms window.

Run `make check` with a C++17 compiler to compare the frequency and level estimates against four known tones.

The recorder keeps the last six seconds in a ring buffer. Automatic capture waits two seconds after a loud sample, so the event lands at exactly four seconds in the WAV file. There are eight clip slots.

For a repeatable test of the trigger, `make check` also feeds the recorder 20 seconds of motor noise and impacts. At −10 dBFS, three impacts should produce clips after the buffer warms up.
