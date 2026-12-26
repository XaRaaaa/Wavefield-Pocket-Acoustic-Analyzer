# Wavefield

Wavefield analyzes 16 kHz mono audio in blocks of 512 samples. Each block adds 32 ms of sound to the previous block, giving the FFT a 64 ms window.

Run `make check` with a C++17 compiler to compare the frequency and level estimates against four known tones.