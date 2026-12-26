#include "wavefield/analyzer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wf {
namespace {
constexpr float tau = 6.283185307179586f;
float db(float amplitude) {
    return 20.0f * log10f(std::max(amplitude, 0.00001f));
}
}

Analyzer::Analyzer() {
    reset();
    for (unsigned i = 0; i < fftSize; ++i) {
        const float a = tau * i / fftSize;
        window_[i] = 0.5f - 0.5f * cosf(a);
        if (i < bins) {
            cosine_[i] = cosf(a);
            sine_[i] = -sinf(a);
        }
    }
}

void Analyzer::reset() {
    std::memset(previous_, 0, sizeof(previous_));
    lastX_ = lastY_ = 0.f;
}

// In-place, radix-2, decimation in time. Twiddle tables stay in internal RAM.
void Analyzer::transform() {
    unsigned j = 0;
    for (unsigned i = 1; i < fftSize; ++i) {
        unsigned bit = fftSize >> 1;
        while (j & bit) { j ^= bit; bit >>= 1; }
        j |= bit;
        if (i < j) std::swap(re_[i], re_[j]); // imaginary inputs are zero
    }
    for (unsigned half = 1; half < fftSize; half *= 2) {
        const unsigned step = fftSize / (2 * half);
        for (unsigned base = 0; base < fftSize; base += 2 * half) {
            for (unsigned k = 0; k < half; ++k) {
                const unsigned i = base + k, other = i + half;
                const float c = cosine_[k * step], s = sine_[k * step];
                const float r = re_[other] * c - im_[other] * s;
                const float t = re_[other] * s + im_[other] * c;
                re_[other] = re_[i] - r;
                im_[other] = im_[i] - t;
                re_[i] += r;
                im_[i] += t;
            }
        }
    }
}

void Analyzer::analyze(const int16_t* input, int16_t* filtered, Frame& out) {
    float sum = 0;
    int peak = 0;
    out.clipped = 0;
    for (unsigned i = 0; i < hop; ++i) {
        const float x = input[i];
        const float y = x - lastX_ + 0.992f * lastY_; // DC blocker, ~20 Hz
        lastX_ = x;
        lastY_ = y;
        if (x <= -32767 || x >= 32767 || fabsf(y) >= 32768) out.clipped = 1;
        const auto sample = static_cast<int16_t>(std::clamp(y, -32768.f, 32767.f));
        filtered[i] = sample;
        sum += static_cast<float>(sample) * sample;
        peak = std::max(peak, std::abs(static_cast<int>(sample)));
        re_[i] = previous_[i] * window_[i];
        re_[hop + i] = sample * window_[hop + i];
        previous_[i] = sample;
    }
    out.rmsDb = db(sqrtf(sum / hop) / 32768.f);
    out.peakDb = db(peak / 32768.f);
    for (unsigned i = 0; i < scopeSize; ++i)
        out.scope[i] = static_cast<int8_t>(filtered[i] * 127 / std::max(1, peak));
    std::memset(im_, 0, sizeof(im_));
    transform();

    // One-sided amplitude corrected for a periodic Hann's 0.5 coherent gain.
    constexpr float scale = 4.0f / (fftSize * 32768.f);
    unsigned best = 1;
    for (unsigned i = 0; i < bins; ++i) {
        const float power = re_[i] * re_[i] + im_[i] * im_[i];
        const float mag = sqrtf(power) * scale * (i == 0 ? 0.5f : 1.f);
        re_[i] = db(mag);
        out.spectrum[i] = static_cast<uint8_t>(
            std::clamp(re_[i] - floorDb + 0.5f, 0.f, 100.f));
        if (i && re_[i] > re_[best]) best = i;
    }
    float offset = 0;
    if (best + 1 < bins) {
        const float a = re_[best - 1], b = re_[best], c = re_[best + 1];
        const float curve = a - 2 * b + c;
        if (curve < -1e-5f) offset = std::clamp(0.5f * (a - c) / curve, -0.5f, 0.5f);
    }
    out.frequency = re_[best] > -80.f ? (best + offset) * sampleRate / fftSize : 0.f;
}
} // namespace wf
