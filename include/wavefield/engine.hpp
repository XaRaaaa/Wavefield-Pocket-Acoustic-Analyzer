#pragma once

#include "wavefield/analyzer.hpp"

namespace wf {
constexpr unsigned historyFrames = 12 * sampleRate / hop;
constexpr unsigned clipSamples = 6 * sampleRate, postSamples = 2 * sampleRate;
constexpr unsigned maxClips = 8;
static_assert(historyFrames * hop == 12 * sampleRate, "History duration");

struct Clip {
    uint32_t id, samples, source;
    uint64_t endSample;
    bool automatic;
    int16_t pcm[clipSamples];
};

// Put these large rings in PSRAM on the XIAO. Unwritten slots are never read.
struct Storage {
    int16_t ring[clipSamples];
    Frame history[historyFrames];
    Clip clips[maxClips];
};

class Engine {
public:
    explicit Engine(Storage& storage);
    // Caller serializes access to the engine. Audio thread never performs I/O here.
    void process(const int16_t* input);
    bool trigger(bool armed, int thresholdDb);
    bool autoSet();
    bool waiting() const { return armed_ && !remaining_ && !ready_; }
    uint32_t save();
    bool erase(uint32_t id);
    void discontinuity(uint32_t source);
    const Clip* clip(uint32_t id) const;
    const Clip& at(unsigned rank) const { return data_.clips[order_[rank]]; }
    unsigned count() const { return count_; }
    bool armed() const { return armed_; }
    int threshold() const { return threshold_; }
    uint32_t pending() const { return remaining_; }
    unsigned buffered() const { return filled_; }
    uint64_t elapsed() const { return elapsed_; }
    uint32_t source() const { return source_; }
    uint32_t sequence() const { return sequence_; }
    // Binary response = first sequence, count, latest sequence, then contiguous frames.
    size_t frames(uint32_t after, uint8_t* dest, size_t capacity) const;
private:
    void append(const int16_t* input, unsigned n);
    uint32_t commit(bool automatic);
    Storage& data_;
    Analyzer analyzer_;
    int16_t filtered_[hop];
    unsigned order_[maxClips], count_ = 0;
    unsigned head_ = 0, filled_ = 0, frameCount_ = 0, frameHead_ = 0;
    uint32_t source_ = 0, sequence_ = 0, nextId_ = 1;
    uint64_t elapsed_ = 0;
    bool armed_ = false, ready_ = false;
    int threshold_ = -22, thresholdPeak_ = 0;
    unsigned remaining_ = 0, quiet_ = 0;
};

constexpr size_t wavCapacity = 44 + clipSamples * 2;
size_t makeWav(const Clip& clip, uint8_t* dest, size_t capacity);
} // namespace wf
