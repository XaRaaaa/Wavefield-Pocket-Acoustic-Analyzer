#include "scenes.hpp"
#include "wavefield/analyzer.hpp"
#include <algorithm>
#include <cmath>

namespace wf {
namespace {
constexpr double tau = 6.283185307179586;
double bell(double x) {
    if (x <= 0 || x >= 1) return 0;
    const double w = std::sin(x * tau / 2);
    return w * w;
}
double oscillator(double& phase, double hz) {
    phase = std::fmod(phase + tau * hz / sampleRate, tau);
    return std::sin(phase);
}
}

double Scene::noise() {
    rng_ = 1664525u * rng_ + 1013904223u;
    return rng_ / 2147483648.0 - 1.0;
}

double Scene::forest(double t) {
    const double white = noise();
    wind_ += 0.17 * (white - wind_);
    rumble_ += 0.026 * (white - rumble_);
    double signal = (0.48 + 0.17 * std::sin(1.21 * t) + 0.11 * std::sin(4.3*t)) *
                    (0.0028 * white + 0.021 * wind_ + 0.125 * rumble_);
    // Overlapping frequency-modulated calls, with separate envelopes and harmonics.
    const double u = std::fmod(t, 3.82);
    const double a = std::min(1.0, u / 0.68);
    double env = bell(a);
    double hz = 1380 + 1380 * a + 340 * std::sin(a * 5) + 40 * std::sin(83*t);
    if (u > 0.61 && u < 1.68) {
        const double q = (u - 0.61) / 0.268;
        const double v = q - std::floor(q);
        env = bell(v) * (0.92 - q * 0.13);
        hz = 2480 + 260 * std::sin(v * 5.1) - 520 * v - 85 * q;
    }
    hz += 300 * std::sin(std::floor(t/3.82) * 4.23);
    const double fundamental = oscillator(phase_[0], hz);
    signal += env * (0.20 + 0.043 * std::sin(3.8*t)) *
              (fundamental + 0.27 * std::sin(2 * phase_[0])
               + 0.062 * std::sin(3 * phase_[0]));
    const double v = std::fmod(t + 0.68, 2.73);
    const double p = std::fmod(v, 0.154) / 0.154;
    const double trill = bell(v / 1.16) * (0.2 + 0.8 * bell(p));
    const double chirp = 3820 + 410 * std::sin(3.1*t) + 640 * p + 120 * std::sin(46*t);
    signal += 0.055 * trill * oscillator(phase_[1], chirp);
    const double x = std::fmod(t + 1.23, 4.9);
    const double low = std::fmod(x, 0.53) / 0.53;
    signal += 0.098 * bell(x / 2.1) * bell(low) *
              oscillator(phase_[2], 1040 - 320 * low + 96 * std::sin(6 * low));
    signal += 0.009 * bell(std::fmod(t, 0.09) / 0.09) * (0.5 + 0.45 * std::sin(2.8*t)) *
              oscillator(phase_[3], 6180 + 50 * std::sin(41*t) + 95 * noise());
    // A softer answering call between the louder bursts.
    const double reply = std::max(0.0, (u - 1.66) / 2.08);
    const double pitch = 2110 + 670 * std::sin(t * 1.76) + 255 * std::sin(t * 14.6)
                         + 45 * std::sin(t * 91);
    const double whistle = oscillator(phase_[4], pitch);
    signal += 0.09 * bell(reply) * (0.65 + 0.34 * std::sin(t*29)) *
              (whistle + 0.24 * std::sin(2*phase_[4]) + 0.06 * std::sin(3*phase_[4]));
    // Short broadband transients exercise peak capture even with long FFT windows.
    const double rustle = std::fmod(t + 0.52, 2.34);
    return signal + std::exp(-rustle*19) * (wind_*0.16 + white*0.031);
}

void Scene::render(uint32_t source, int16_t* block) {
    if (source != source_) {
        *this = Scene{};
        source_ = source;
    }
    for (unsigned i = 0; i < hop; ++i) {
        const double t = static_cast<double>(cursor_++) / sampleRate;
        double sample = 0;
        if (source == Forest) sample = forest(t);
        if (source == Reference) sample = 0.25 * oscillator(phase_[0], 1000);
        if (source == Sweep) {
            const double x = std::fmod(t, 6.0) / 6.0;
            sample = 0.19 * oscillator(phase_[0], 125 * std::pow(60.0, x)) + 0.003 * noise();
        }
        if (source == Machine) {
            const double rpm = 180 + 46 * std::sin(1.4 * t) + 18 * std::sin(3.1 * t);
            for (int k = 0; k < 6; ++k)
                sample += (0.075 / (k+1)) * oscillator(phase_[k], rpm * (1 + k*k));
            const double knock = std::fmod(t, 3.7);
            sample += noise() * (0.009 + 0.36 * std::exp(-knock * 29));
        }
        block[i] = static_cast<int16_t>(std::clamp(sample * 32768.0, -32768.0, 32767.0));
    }
}
} // namespace wf
