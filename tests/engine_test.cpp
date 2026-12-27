#include "wavefield/engine.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

using namespace wf;
using Block = std::array<int16_t, hop>;

void feed(Engine& e, unsigned blocks, const Block& b = {}) {
    while (blocks--) e.process(b.data());
}

void captures() {
    auto data = std::make_unique<Storage>();
    Engine e(*data);
    assert(!e.trigger(true, 1) && !e.trigger(true, -61) && !e.armed());
    assert(e.trigger(true, -12));
    assert(!e.save());
    feed(e, 400);
    Block b{};
    b[173] = 25000;
    e.process(b.data());
    assert(e.pending() == postSamples - (hop - 173));
    feed(e, 61);
    assert(e.count() == 0);
    feed(e, 1);
    assert(e.count() == 1 && !e.pending() && e.waiting());
    const Clip& c = e.at(0);
    assert(c.pcm[63999] == 0 && c.pcm[64000] == 25000);
    assert(c.samples == 96000 && c.automatic);
    assert(c.endSample == 400 * hop + 173 + postSamples);
    std::array<uint8_t, wavCapacity> bytes;
    assert(!makeWav(c, bytes.data(), wavCapacity - 1));
    assert(makeWav(c, bytes.data(), bytes.size()) == 192044);
    assert(!memcmp(bytes.data(), "RIFF", 4) && !memcmp(bytes.data() + 8, "WAVEfmt ", 8));
    assert(bytes[44 + 128000] == 0xa8 && bytes[45 + 128000] == 0x61);
    feed(e, 80, b); // cannot retrigger without half a second of quiet
    assert(e.count() == 1);
    feed(e, 16);
    assert(!e.waiting());
    e.process(b.data());
    feed(e, 63);
    assert(e.count() == 2);
    e.trigger(false, -12);
    for (unsigned i = 0; i < maxClips; ++i) assert(e.save() == 3 + i);
    assert(!e.clip(1) && !e.clip(2) && e.count() == maxClips);
    assert(!e.erase(0) && e.erase(7) && !e.erase(7));
    assert(e.save() == 11 && e.at(0).id == 11 && !e.at(0).automatic);
    for (unsigned i = 1; i < maxClips; ++i) assert(e.at(i).id < e.at(i - 1).id);
    e.discontinuity(1);
    feed(e, 187);
    assert(!e.save());
    e.process(b.data());
    auto id = e.save();
    assert(e.clip(id)->pcm[clipSamples - hop + 173] == 25000 && e.clip(id)->source == 1);
    e.trigger(true, -20);
    e.process(b.data());
    assert(e.pending() > 0);
    e.trigger(false, -20);
    assert(!e.pending());
    std::puts("Trigger alignment, rearm, WAV, rolling capture and eviction passed");
}

void autoSet() {
    auto data = std::make_unique<Storage>();
    Engine e(*data);
    assert(!e.autoSet());
    feed(e, 94);
    assert(e.autoSet() && e.threshold() == -60);
    Block ambient{};
    ambient[155] = 1036; // about -30 dBFS
    feed(e, 400, ambient);
    Block outlier{};
    outlier[0] = 31000;
    feed(e, 4, outlier);
    assert(e.autoSet() && e.threshold() == -24 && !e.armed());
    feed(e, 1, outlier);
    assert(e.autoSet() && e.threshold() == -3);
    assert(e.trigger(true, -10));
    e.process(outlier.data());
    assert(e.pending() && !e.autoSet());
    std::puts("Ambient percentile, outlier rejection and threshold limits passed");
}

void frames() {
    auto data = std::make_unique<Storage>();
    Engine e(*data);
    feed(e, 410);
    uint32_t headers[3];
    constexpr unsigned capacity = 12 + 40 * sizeof(Frame);
    uint8_t dest[capacity];
    assert(!e.frames(0, dest, 11));
    assert(e.frames(0, dest, capacity) == capacity);
    std::memcpy(headers, dest, 12);
    assert(headers[0] == 36 && headers[1] == 40 && headers[2] == 410);
    e.frames(370, dest, capacity);
    std::memcpy(headers, dest, 12);
    assert(headers[0] == 371 && headers[1] == 40);
    for (unsigned i = 0; i < 40; ++i) {
        Frame frame;
        std::memcpy(&frame, dest + 12 + i * sizeof(Frame), sizeof(Frame));
        assert(frame.rmsDb < -99.9f && !frame.frequency);
    }
    assert(e.frames(410, dest, capacity) == 12);
    e.discontinuity(2);
    assert(e.frames(0, dest, capacity) == 12);
    std::puts("Bounded frame history and rollover passed");
}

int main() {
    captures();
    autoSet();
    frames();
}
