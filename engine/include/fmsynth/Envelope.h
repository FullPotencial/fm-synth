#pragma once

namespace fmsynth {

// Placeholder attack/release envelope, linear, to avoid clicks.
// Replaced by the multi-stage envelope in milestone 3 of the spec.
class Envelope {
public:
    void setSampleRate(double sampleRate) noexcept;
    void setAttack(double seconds) noexcept;
    void setRelease(double seconds) noexcept;

    void gateOn() noexcept;
    void gateOff() noexcept;
    void reset() noexcept;

    bool isActive() const noexcept { return stage != Stage::Idle; }
    float process() noexcept;

private:
    enum class Stage { Idle, Attack, Sustain, Release };

    void updateSteps() noexcept;

    double sampleRate = 48000.0;
    double attackSeconds = 0.005;
    double releaseSeconds = 0.3;
    float attackStep = 0.0f;
    float releaseStep = 0.0f;
    float level = 0.0f;
    Stage stage = Stage::Idle;
};

} // namespace fmsynth
