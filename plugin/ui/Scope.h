#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>

namespace ui {

// The last few thousand output samples, written by the audio thread and
// read by the scope. Lock-free: a reader may see a half-updated block,
// which only shows as one odd frame.
class ScopeBuffer {
public:
    static constexpr int kSize = 8192;

    void push(const float* left, const float* right, int count) noexcept {
        int w = write.load(std::memory_order_relaxed);
        for (int i = 0; i < count; ++i) {
            data[static_cast<size_t>(w)] = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            w = (w + 1) & (kSize - 1);
        }
        write.store(w, std::memory_order_release);
    }
    // Copies the newest `count` samples (oldest first).
    void read(float* out, int count) const noexcept {
        const int w = write.load(std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
            out[i] = data[static_cast<size_t>((w - count + i + kSize) & (kSize - 1))];
    }

private:
    std::array<float, kSize> data{};
    std::atomic<int> write{0};
};

// Oscilloscope (triggered on a rising zero crossing) over a spectrum.
class Scope final : public juce::Component, private juce::Timer {
public:
    explicit Scope(const ScopeBuffer& buffer);
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;

    static constexpr int kFftOrder = 12;
    static constexpr int kFftSize = 1 << kFftOrder;

    const ScopeBuffer& buffer;
    juce::dsp::FFT fft{kFftOrder};
    juce::dsp::WindowingFunction<float> window{kFftSize, juce::dsp::WindowingFunction<float>::hann};
    std::array<float, kFftSize> samples{};
    std::array<float, kFftSize * 2> spectrum{};
    std::array<float, kFftSize / 2> smoothed{}; // dB, with a little fall-off
    double sampleRate = 48000.0;

public:
    void setSampleRate(double rate) { sampleRate = rate > 0.0 ? rate : 48000.0; }
};

} // namespace ui
