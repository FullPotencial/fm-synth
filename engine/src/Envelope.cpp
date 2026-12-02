#include "fmsynth/Envelope.h"

#include <algorithm>
#include <cmath>

namespace fmsynth {

namespace {
// curve = +-1 maps to an exponent of +-kMaxCurve. 6 gives a strong but still
// usable bend; |k| below kLinearThreshold is treated as a straight line.
constexpr double kMaxCurve = 6.0;
constexpr double kLinearThreshold = 1e-3;
} // namespace

EnvelopeShape EnvelopeShape::adsr(float attack, float decay, float sustain, float release) noexcept {
    EnvelopeShape s;
    s.points[0] = {attack, 1.0f, 0.0f};
    s.points[1] = {decay, std::clamp(sustain, 0.0f, 1.0f), -0.6f};
    s.points[2] = {release, 0.0f, -0.6f};
    s.numPoints = 3;
    s.sustainPoint = 1;
    return s;
}

void Envelope::setSampleRate(double newSampleRate) noexcept {
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
}

void Envelope::setShape(const EnvelopeShape& newShape) noexcept {
    shape = newShape;
    shape.numPoints = std::clamp(shape.numPoints, 0, EnvelopeShape::kMaxPoints);
    if (shape.sustainPoint >= shape.numPoints)
        shape.sustainPoint = -1;
    if (shape.loopEnd >= shape.numPoints || shape.loopStart >= shape.loopEnd)
        shape.loopStart = shape.loopEnd = -1;
    // A loop whose segments all take zero time would spin forever.
    if (shape.loopStart >= 0) {
        float loopTime = 0.0f;
        for (int i = shape.loopStart + 1; i <= shape.loopEnd; ++i)
            loopTime += std::max(0.0f, shape.points[static_cast<size_t>(i)].time);
        if (loopTime * sampleRate < 1.0)
            shape.loopStart = shape.loopEnd = -1;
    }
}

void Envelope::setTimeScale(float all, float first) noexcept {
    timeScale = std::max(0.0f, all);
    firstSegmentScale = std::max(0.0f, first);
}

void Envelope::reset() noexcept {
    stage = Stage::Idle;
    gate = false;
    level = 0.0f;
}

void Envelope::gateOn() noexcept {
    gate = true;
    if (shape.numPoints == 0) {
        stage = Stage::Idle;
        level = 0.0f;
        return;
    }
    startSegment(0);
}

void Envelope::gateOff() noexcept {
    if (!gate)
        return;
    gate = false;
    if (stage == Stage::Idle || shape.sustainPoint < 0)
        return; // one-shot envelopes play on
    // Jump to the release segments from wherever we are, even mid-attack.
    if (segment <= shape.sustainPoint || stage == Stage::Sustain)
        startSegment(shape.sustainPoint + 1);
}

void Envelope::startSegment(int index) noexcept {
    if (index >= shape.numPoints) {
        stage = Stage::Idle;
        level = 0.0f;
        return;
    }
    segment = index;
    stage = Stage::Segment;
    const EnvelopePoint& p = shape.points[static_cast<size_t>(index)];
    startLevel = level;
    targetLevel = std::clamp(p.level, 0.0f, 1.0f);

    const double scale = static_cast<double>(timeScale) * (index == 0 ? firstSegmentScale : 1.0f);
    const double length = std::max(0.0, static_cast<double>(p.time)) * scale * sampleRate;
    samplesLeft = static_cast<int>(std::lround(length));
    if (samplesLeft <= 0) {
        level = targetLevel;
        finishSegment();
        return;
    }

    const double k = std::clamp(static_cast<double>(p.curve), -1.0, 1.0) * kMaxCurve;
    linear = std::abs(k) < kLinearThreshold;
    if (linear) {
        progress = 0.0;
        linearStep = 1.0 / samplesLeft;
    } else {
        progress = 1.0; // e^(k*0)
        growth = std::exp(k / samplesLeft);
        curveNorm = 1.0 / (1.0 - std::exp(k));
    }
}

void Envelope::finishSegment() noexcept {
    level = targetLevel;
    if (gate && segment == shape.loopEnd && shape.loopStart >= 0) {
        startSegment(shape.loopStart + 1);
        return;
    }
    if (gate && segment == shape.sustainPoint) {
        stage = Stage::Sustain;
        return;
    }
    startSegment(segment + 1);
}

float Envelope::process() noexcept {
    if (stage != Stage::Segment)
        return level;

    double x;
    if (linear) {
        progress += linearStep;
        x = progress;
    } else {
        progress *= growth;
        x = (1.0 - progress) * curveNorm;
    }
    level = startLevel + (targetLevel - startLevel) * static_cast<float>(x);

    if (--samplesLeft <= 0)
        finishSegment();
    return level;
}

} // namespace fmsynth
