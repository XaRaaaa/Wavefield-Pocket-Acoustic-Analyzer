#include "wavefield/engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wf {
Engine::Engine(Storage& storage) : data_(storage) {
    for (unsigned i = 0; i < maxClips; ++i) order_[i] = i;
    trigger(false, threshold_);
}

void Engine::discontinuity(uint32_t source) {
    // Keep finished clips, but never splice different streams into one recording.
    head_ = filled_ = frameCount_ = frameHead_ = 0;
    remaining_ = quiet_ = 0;
    ready_ = armed_;
    source_ = source;
    analyzer_.reset();
}

bool Engine::trigger(bool armed, int db) {
    if (db < -60 || db > -3) return false;
    threshold_ = db;
    thresholdPeak_ = static_cast<int>(ceilf(32768.f * powf(10.f, db / 20.f)));
    armed_ = armed;
    ready_ = armed && !remaining_;
    if (!armed) remaining_ = 0;
    quiet_ = 0;
    return true;
}

bool Engine::autoSet() {
    // Use a high percentile so a single click during setup won't set the level.
    constexpr unsigned n = (3 * sampleRate + hop - 1) / hop;
    if (frameCount_ < n || remaining_) return false;
    float peaks[n];
    for (unsigned i = 0; i < n; ++i)
        peaks[i] = data_.history[(frameHead_ + historyFrames - n + i) % historyFrames].peakDb;
    constexpr unsigned index = (95 * n + 99) / 100 - 1;
    std::nth_element(peaks, peaks + index, peaks + n);
    const int db = static_cast<int>(std::lround(peaks[index])) + 6;
    return trigger(armed_, std::clamp(db, -60, -3));
}

void Engine::append(const int16_t* input, unsigned n) {
    unsigned first = std::min(n, clipSamples - head_);
    std::memcpy(data_.ring + head_, input, first * 2);
    if (first < n) std::memcpy(data_.ring, input + first, (n - first) * 2);
    head_ = (head_ + n) % clipSamples;
    filled_ = std::min(filled_ + n, clipSamples);
    elapsed_ += n;
}

void Engine::process(const int16_t* input) {
    Frame& frame = data_.history[frameHead_];
    analyzer_.analyze(input, filtered_, frame);
    frameHead_ = (frameHead_ + 1) % historyFrames;
    frameCount_ = std::min(historyFrames, frameCount_ + 1);
    ++sequence_;

    unsigned i = 0;
    if (armed_ && !remaining_) {
        // Sample-accurate trigger, even for an impulse between FFT hops.
        for (; i < hop; ++i) {
            const int peak = std::abs(static_cast<int>(filtered_[i]));
            if (!ready_) {
                quiet_ = peak * 2 < thresholdPeak_ ? quiet_ + 1 : 0;
                if (quiet_ >= sampleRate / 2) ready_ = true;
            } else if (filled_ + i >= clipSamples - postSamples && peak >= thresholdPeak_) {
                remaining_ = postSamples;
                ready_ = false;
                quiet_ = 0;
                break;
            }
        }
        append(filtered_, i);
    }
    if (remaining_) {
        const unsigned n = std::min(hop - i, remaining_);
        append(filtered_ + i, n);
        remaining_ -= n;
        i += n;
        if (remaining_ == 0) commit(true);
    }
    if (i < hop) append(filtered_ + i, hop - i);
}

uint32_t Engine::save() {
    return filled_ == clipSamples ? commit(false) : 0;
}

uint32_t Engine::commit(bool automatic) {
    // Reorder slot indices, never move the other ~1.3 MB of recordings.
    if (count_ < maxClips) ++count_;
    const unsigned slot = order_[count_ - 1];
    for (unsigned i = count_ - 1; i > 0; --i) order_[i] = order_[i - 1];
    order_[0] = slot;
    Clip& c = data_.clips[slot];
    c.id = nextId_++;
    if (!nextId_) ++nextId_;
    c.endSample = elapsed_;
    c.source = source_;
    c.samples = filled_;
    c.automatic = automatic;
    const unsigned n = clipSamples - head_;
    std::memcpy(c.pcm, data_.ring + head_, n * 2);
    std::memcpy(c.pcm + n, data_.ring, head_ * 2);
    return c.id;
}

const Clip* Engine::clip(uint32_t id) const {
    for (unsigned i = 0; i < count_; ++i)
        if (at(i).id == id) return &at(i);
    return nullptr;
}

bool Engine::erase(uint32_t id) {
    for (unsigned i = 0; i < count_; ++i) {
        if (at(i).id != id) continue;
        const unsigned freed = order_[i];
        for (; i + 1 < count_; ++i) order_[i] = order_[i + 1];
        order_[--count_] = freed;
        return true;
    }
    return false;
}

size_t Engine::frames(uint32_t after, uint8_t* dest, size_t capacity) const {
    constexpr unsigned header = 12;
    if (capacity < header) return 0;
    const unsigned available = std::min<uint32_t>(frameCount_, sequence_ - after);
    const unsigned count = std::min<size_t>(available, (capacity - header) / sizeof(Frame));
    const uint32_t meta[] = {sequence_ - available + 1, count, sequence_};
    std::memcpy(dest, meta, header);
    const unsigned offset = (frameHead_ + historyFrames - available) % historyFrames;
    const unsigned first = std::min(historyFrames - offset, count);
    std::memcpy(dest + header, data_.history + offset, first * sizeof(Frame));
    if (first < count)
        std::memcpy(dest + header + first * sizeof(Frame), data_.history,
                    (count - first) * sizeof(Frame));
    return header + count * sizeof(Frame);
}

size_t makeWav(const Clip& clip, uint8_t* dest, size_t capacity) {
    if (clip.samples > clipSamples || capacity < 44 + clip.samples * 2) return 0;
    const uint32_t bytes = clip.samples * 2;
    auto field = [dest](unsigned offset, uint32_t value, unsigned size = 4) {
        for (unsigned i = 0; i < size; ++i) dest[offset + i] = value >> (8 * i);
    };
    std::memcpy(dest, "RIFF", 4);
    field(4, bytes + 36);
    std::memcpy(dest + 8, "WAVEfmt ", 8);
    field(16, 16);
    field(20, 1, 2); // linear PCM
    field(22, 1, 2); // mono
    field(24, sampleRate);
    field(28, sampleRate * 2);
    field(32, 2, 2);
    field(34, 16, 2);
    std::memcpy(dest + 36, "data", 4);
    field(40, bytes);
    std::memcpy(dest + 44, clip.pcm, bytes);
    return bytes + 44;
}
} // namespace wf
