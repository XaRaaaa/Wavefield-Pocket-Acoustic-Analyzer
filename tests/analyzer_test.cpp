#include "wavefield/analyzer.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

using namespace wf;
using Block = std::array<int16_t, hop>;

int main() {
    Analyzer analyzer;
    Block b{}, filtered{};
    Frame f{};
    analyzer.analyze(b.data(), filtered.data(), f);
    assert(f.frequency == 0 && f.rmsDb <= -99.9f);
    for (float hz : {440.f, 1000.f, 3255.3f, 7020.f}) {
        analyzer.reset();
        for (int i = 0; i < 10; ++i) {
            for (unsigned n = 0; n < hop; ++n)
                b[n] = std::lround(16384 * sin(6.283185307179586 * (i * hop + n) * hz / sampleRate));
            analyzer.analyze(b.data(), filtered.data(), f);
        }
        std::printf("Input %7.1f Hz  measured %7.2f Hz  %.2f dBFS RMS\n", hz, f.frequency, f.rmsDb);
        assert(std::abs(f.frequency - hz) < 0.35f);
        assert(std::abs(f.rmsDb + 9.03f) < 0.18f && !f.clipped);
        assert(std::abs(f.peakDb + 6.02f) < 0.12f);
        if (hz == 1000) assert(f.spectrum[64] == 94);
    }
    b.fill(-32768);
    analyzer.analyze(b.data(), filtered.data(), f);
    assert(f.clipped);
    b.fill(8000);
    for (int i = 0; i < 10; ++i) analyzer.analyze(b.data(), filtered.data(), f);
    assert(f.rmsDb <= -99.9f);
}
