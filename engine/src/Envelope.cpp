#include "fmsynth/Envelope.h"

#include <algorithm>

namespace fmsynth {

void Envelope::setSampleRate(double newSampleRate) noexcept {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    updateSteps();
}

void Envelope::setAttack(double seconds) noexcept {
    attackSeconds = std::max(seconds, 0.0);
    updateSteps();
}

void Envelope::setRelease(double seconds) noexcept {
    releaseSeconds = std::max(seconds, 0.0);
    updateSteps();
}

void Envelope::updateSteps() noexcept {
    const auto stepFor = [this](double seconds) {
        const double samples = seconds * sampleRate;
        return samples < 1.0 ? 1.0f : static_cast<float>(1.0 / samples);
    };
    attackStep = stepFor(attackSeconds);
    releaseStep = stepFor(releaseSeconds);
}

void Envelope::gateOn() noexcept { stage = Stage::Attack; }

void Envelope::gateOff() noexcept {
    if (stage != Stage::Idle)
        stage = Stage::Release;
}

void Envelope::reset() noexcept {
    level = 0.0f;
    stage = Stage::Idle;
}

float Envelope::process() noexcept {
    switch (stage) {
    case Stage::Idle:
        break;
    case Stage::Attack:
        level += attackStep;
        if (level >= 1.0f) {
            level = 1.0f;
            stage = Stage::Sustain;
        }
        break;
    case Stage::Sustain:
        break;
    case Stage::Release:
        level -= releaseStep;
        if (level <= 0.0f) {
            level = 0.0f;
            stage = Stage::Idle;
        }
        break;
    }
    return level;
}

} // namespace fmsynth
