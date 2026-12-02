#include "fmsynth/Oversampler.h"

#include <cmath>
#include <numbers>

namespace fmsynth {

namespace {

// Transition band of each 2x stage, as a fraction of its input rate. At 2x
// on 48 kHz that keeps the passband flat to about 20 kHz; 12 coefficients
// give well over 100 dB of stopband attenuation.
constexpr double kTransition = 0.04;

double integerPower(double x, int n) {
    double r = 1.0;
    for (int i = 0; i < n; ++i)
        r *= x;
    return r;
}

// Elliptic-filter series from HIIR's PolyphaseIir2Designer.
double accNumerator(double q, int order, int c) {
    double acc = 0.0;
    double term;
    int i = 0;
    int sign = 1;
    do {
        term = integerPower(q, i * (i + 1)) * std::sin((i * 2 + 1) * c * std::numbers::pi / order) * sign;
        acc += term;
        sign = -sign;
        ++i;
    } while (std::abs(term) > 1e-100 && i < 100);
    return acc;
}

double accDenominator(double q, int order, int c) {
    double acc = 0.0;
    double term;
    int i = 1;
    int sign = -1;
    do {
        term = integerPower(q, i * i) * std::cos(i * 2 * c * std::numbers::pi / order) * sign;
        acc += term;
        sign = -sign;
        ++i;
    } while (std::abs(term) > 1e-100 && i < 100);
    return acc;
}

} // namespace

std::array<double, Downsampler2x::kNumCoefs> Downsampler2x::designCoefficients(double transition) noexcept {
    double k = std::tan((1.0 - transition * 2.0) * std::numbers::pi / 4.0);
    k *= k;
    const double kksqrt = std::pow(1.0 - k * k, 0.25);
    const double e = 0.5 * (1.0 - kksqrt) / (1.0 + kksqrt);
    const double e2 = e * e;
    const double e4 = e2 * e2;
    const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));

    const int order = kNumCoefs * 2 + 1;
    std::array<double, kNumCoefs> out{};
    for (int index = 0; index < kNumCoefs; ++index) {
        const int c = index + 1;
        const double num = accNumerator(q, order, c) * std::pow(q, 0.25);
        const double den = accDenominator(q, order, c) + 0.5;
        const double ww = num / den;
        const double wwsq = ww * ww;
        const double x = std::sqrt((1.0 - wwsq * k) * (1.0 - wwsq / k)) / (1.0 + wwsq);
        out[static_cast<size_t>(index)] = (1.0 - x) / (1.0 + x);
    }
    return out;
}

Downsampler2x::Downsampler2x() noexcept {
    // Designed once; every instance shares the same values.
    static const auto designed = designCoefficients(kTransition);
    for (size_t i = 0; i < coefs.size(); ++i)
        coefs[i] = static_cast<float>(designed[i]);
}

void Downsampler2x::reset() noexcept {
    xState.fill(0.0f);
    yState.fill(0.0f);
}

float Downsampler2x::process(float first, float second) noexcept {
    // Even coefficients filter the newer sample, odd ones the older; the
    // two paths differ in phase by 90 degrees in the passband and by 270 in
    // the stopband, so their average keeps the low half and cancels the top.
    float a = second;
    float b = first;
    for (size_t i = 0; i < coefs.size(); i += 2) {
        const float ya = coefs[i] * (a - yState[i]) + xState[i];
        xState[i] = a;
        yState[i] = ya;
        a = ya;

        const size_t j = i + 1;
        const float yb = coefs[j] * (b - yState[j]) + xState[j];
        xState[j] = b;
        yState[j] = yb;
        b = yb;
    }
    return 0.5f * (a + b);
}

void Oversampler::setFactor(int newFactor) noexcept {
    int stages = 0;
    if (newFactor >= 8)
        stages = 3;
    else if (newFactor >= 4)
        stages = 2;
    else if (newFactor >= 2)
        stages = 1;
    numStages = stages;
    factor = 1 << stages;
    reset();
}

void Oversampler::reset() noexcept {
    for (auto& s : left)
        s.reset();
    for (auto& s : right)
        s.reset();
}

void Oversampler::downsample(float* inLeft, float* inRight, float* outLeft, float* outRight, int numOut) noexcept {
    int length = numOut * factor;
    for (int stage = 0; stage < numStages; ++stage) {
        const int half = length / 2;
        const bool last = stage == numStages - 1;
        float* dstL = last ? outLeft : inLeft;
        float* dstR = last ? outRight : inRight;
        auto& dl = left[static_cast<size_t>(stage)];
        auto& dr = right[static_cast<size_t>(stage)];
        // Writing index n only touches input 2n and 2n+1, which were
        // already read, so in-place is safe.
        for (int n = 0; n < half; ++n) {
            dstL[n] = dl.process(inLeft[2 * n], inLeft[2 * n + 1]);
            dstR[n] = dr.process(inRight[2 * n], inRight[2 * n + 1]);
        }
        length = half;
    }
    if (numStages == 0)
        for (int n = 0; n < numOut; ++n) {
            outLeft[n] = inLeft[n];
            outRight[n] = inRight[n];
        }
}

} // namespace fmsynth
