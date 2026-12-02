#pragma once

#include <array>

namespace fmsynth {

// One point of a multi-stage envelope. The segment that ends at this point
// takes `time` seconds to move from wherever the envelope is to `level`.
struct EnvelopePoint {
    float time = 0.0f;  // seconds, 0..30
    float level = 0.0f; // 0..1
    // Shape of the segment: 0 is a straight line; negative moves fast first
    // and settles slowly (natural for decays); positive starts slowly and
    // speeds up. Range -1..1.
    float curve = 0.0f;
};

// Up to 8 points, one optional sustain point and an optional loop.
// The envelope always starts from its current level (0 for a fresh voice),
// so retriggering a sounding voice does not click.
struct EnvelopeShape {
    static constexpr int kMaxPoints = 8;

    std::array<EnvelopePoint, kMaxPoints> points{};
    int numPoints = 0;
    // Index of the point to hold at while the key is down; -1 for none.
    // Without a sustain point the envelope plays through and ignores note off.
    int sustainPoint = -1;
    // While the key is down, reaching loopEnd jumps back to the segment after
    // loopStart. Both -1 (or loopStart >= loopEnd) disables looping.
    int loopStart = -1;
    int loopEnd = -1;

    // Attack/Decay/Sustain/Release built on the multi-stage engine: three
    // points with the sustain on the second one.
    static EnvelopeShape adsr(float attack, float decay, float sustain, float release) noexcept;
};

class Envelope {
public:
    void setSampleRate(double sampleRate) noexcept;

    // The new shape is used from the next segment on; a segment already
    // running keeps its timing.
    void setShape(const EnvelopeShape& shape) noexcept;
    const EnvelopeShape& getShape() const noexcept { return shape; }

    // Multiplies segment times from the next segment on: `all` for every
    // segment (rate scaling), `first` additionally for segment 0 (velocity
    // to attack). 1 leaves the shape's times as they are.
    void setTimeScale(float all, float first) noexcept;

    void gateOn() noexcept;
    void gateOff() noexcept;
    void reset() noexcept;

    bool isActive() const noexcept { return stage != Stage::Idle; }
    float getLevel() const noexcept { return level; }
    float process() noexcept;

private:
    enum class Stage { Idle, Segment, Sustain };

    void startSegment(int index) noexcept;
    void finishSegment() noexcept;

    EnvelopeShape shape{};
    double sampleRate = 48000.0;
    float timeScale = 1.0f;
    float firstSegmentScale = 1.0f;

    Stage stage = Stage::Idle;
    bool gate = false;
    int segment = 0;
    float level = 0.0f;

    // Current segment: level = start + (target - start) * f(x), where x
    // goes 0..1 over `length` samples and f is an exponential curve that is
    // computed by one multiplication per sample.
    float startLevel = 0.0f;
    float targetLevel = 0.0f;
    int samplesLeft = 0;
    bool linear = true;
    double linearStep = 0.0;
    double progress = 0.0; // linear x, or e^(kx) for curved segments
    double growth = 1.0;   // e^(k / length)
    double curveNorm = 1.0; // 1 / (1 - e^k)
};

} // namespace fmsynth
