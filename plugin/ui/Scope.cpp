#include "Scope.h"

#include "Theme.h"

namespace ui {

using namespace juce;

Scope::Scope(const ScopeBuffer& b) : buffer(b) {
    smoothed.fill(-120.0f);
    startTimerHz(30);
}

void Scope::timerCallback() {
    if (!isShowing())
        return;
    buffer.read(samples.data(), kFftSize);
    std::copy(samples.begin(), samples.end(), spectrum.begin());
    std::fill(spectrum.begin() + kFftSize, spectrum.end(), 0.0f);
    window.multiplyWithWindowingTable(spectrum.data(), kFftSize);
    fft.performFrequencyOnlyForwardTransform(spectrum.data(), true);
    for (size_t i = 0; i < smoothed.size(); ++i) {
        const float db = Decibels::gainToDecibels(spectrum[i] * 4.0f / kFftSize, -120.0f);
        smoothed[i] = std::max(db, smoothed[i] - 2.5f);
    }
    repaint();
}

void Scope::paint(Graphics& g) {
    auto area = getLocalBounds().toFloat();
    g.setColour(Colour(0xff121419));
    g.fillRoundedRectangle(area, 7.0f);
    auto wave = area.removeFromTop(area.getHeight() * 0.5f).reduced(6.0f, 4.0f);
    auto spec = area.reduced(6.0f, 4.0f);

    // Scope: find a rising zero crossing in the older half, draw from there.
    const int span = 1024;
    int start = kFftSize - span * 2;
    for (int i = start; i < kFftSize - span; ++i)
        if (samples[static_cast<size_t>(i - 1)] < 0.0f && samples[static_cast<size_t>(i)] >= 0.0f) {
            start = i;
            break;
        }
    float peak = 0.05f;
    for (int i = 0; i < span; ++i)
        peak = std::max(peak, std::abs(samples[static_cast<size_t>(start + i)]));
    Path p;
    for (int i = 0; i < span; ++i) {
        const float x = wave.getX() + wave.getWidth() * static_cast<float>(i) / (span - 1);
        const float y = wave.getCentreY() - samples[static_cast<size_t>(start + i)] / peak * wave.getHeight() * 0.45f;
        if (i == 0)
            p.startNewSubPath(x, y);
        else
            p.lineTo(x, y);
    }
    g.setColour(colours::track);
    g.drawHorizontalLine(roundToInt(wave.getCentreY()), wave.getX(), wave.getRight());
    g.setColour(colours::text);
    g.strokePath(p, PathStrokeType(1.5f));

    // Spectrum: log frequency 30 Hz .. 20 kHz, -90..0 dB.
    Path s;
    const float lo = std::log2(30.0f), hi = std::log2(20000.0f);
    const int bars = 120;
    s.startNewSubPath(spec.getX(), spec.getBottom());
    for (int b = 0; b < bars; ++b) {
        const float hz0 = std::exp2(lo + (hi - lo) * b / bars);
        const float hz1 = std::exp2(lo + (hi - lo) * (b + 1) / bars);
        auto bin0 = static_cast<size_t>(hz0 / sampleRate * kFftSize);
        auto bin1 = std::max(bin0 + 1, static_cast<size_t>(hz1 / sampleRate * kFftSize));
        float db = -120.0f;
        for (size_t k = bin0; k < bin1 && k < smoothed.size(); ++k)
            db = std::max(db, smoothed[k]);
        const float level = jlimit(0.0f, 1.0f, (db + 90.0f) / 90.0f);
        s.lineTo(spec.getX() + spec.getWidth() * (b + 0.5f) / bars, spec.getBottom() - level * spec.getHeight());
    }
    s.lineTo(spec.getRight(), spec.getBottom());
    s.closeSubPath();
    g.setColour(colours::operators.withAlpha(0.35f));
    g.fillPath(s);
    g.setColour(colours::operators);
    g.strokePath(s, PathStrokeType(1.2f));
    g.setColour(colours::dim);
    g.setFont(FontOptions(10.0f));
    for (float hz : {100.0f, 1000.0f, 10000.0f}) {
        const float x = spec.getX() + spec.getWidth() * (std::log2(hz) - lo) / (hi - lo);
        g.drawText(hz >= 1000.0f ? String(roundToInt(hz / 1000.0f)) + "k" : String(roundToInt(hz)),
                   roundToInt(x) - 15, roundToInt(spec.getBottom()) - 12, 30, 12, Justification::centred);
    }
}

} // namespace ui
