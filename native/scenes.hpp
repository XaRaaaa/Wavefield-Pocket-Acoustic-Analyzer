#pragma once

#include "wavefield/source.hpp"

namespace wf {
// Deterministic test stimuli. No microphone, sound files or network required.
class Scene {
public:
    void render(uint32_t source, int16_t* block);
private:
    double noise();
    double forest(double t);
    double phase_[6]{}, wind_ = 0, rumble_ = 0;
    uint64_t cursor_ = 0;
    uint32_t rng_ = 524823, source_ = 0;
};
} // namespace wf
