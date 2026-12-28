#include "wavefield/engine.hpp"
#include "scenes.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace wf;
using Block = std::array<int16_t, hop>;

int main() {
    auto data = std::make_unique<Storage>();
    Engine e(*data);
    e.discontinuity(Machine);
    Scene motor;
    Block b{};
    assert(e.trigger(true, -10));
    // The first impact after the 4 s warm-up is at 7.4 s, then one every 3.7 s.
    for (int i = 0; i < 625; ++i) {
        motor.render(Machine, b.data());
        e.process(b.data());
    }
    assert(e.count() == 3);
    for (unsigned i = 0; i < 3; ++i) {
        const double crossing = double(e.at(2-i).endSample - postSamples) / sampleRate;
        assert(std::abs(crossing - (7.4 + i*3.7)) < .01);
    }
    std::puts("Motor demo isolated all three eligible impacts in 20 seconds");
}
