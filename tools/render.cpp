// Renders one note through the engine to a 32-bit float mono WAV file.
// Usage: fmsynth_render out.wav [midiNote=57] [ratio=1] [index=2] [seconds=2]
#include "fmsynth/Engine.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {

template <typename T>
void writeLE(std::ofstream& out, T value) {
    for (size_t i = 0; i < sizeof(T); ++i)
        out.put(static_cast<char>((static_cast<std::uint64_t>(value) >> (8 * i)) & 0xFF));
}

bool writeWav(const std::string& path, const std::vector<float>& samples, int sampleRate) {
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return false;
    const auto dataBytes = static_cast<std::uint32_t>(samples.size() * sizeof(float));
    out.write("RIFF", 4);
    writeLE<std::uint32_t>(out, 36 + dataBytes);
    out.write("WAVEfmt ", 8);
    writeLE<std::uint32_t>(out, 16);
    writeLE<std::uint16_t>(out, 3); // IEEE float
    writeLE<std::uint16_t>(out, 1); // mono
    writeLE<std::uint32_t>(out, static_cast<std::uint32_t>(sampleRate));
    writeLE<std::uint32_t>(out, static_cast<std::uint32_t>(sampleRate) * 4);
    writeLE<std::uint16_t>(out, 4);
    writeLE<std::uint16_t>(out, 32);
    out.write("data", 4);
    writeLE<std::uint32_t>(out, dataBytes);
    out.write(reinterpret_cast<const char*>(samples.data()), dataBytes);
    return static_cast<bool>(out);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s out.wav [midiNote] [ratio] [index] [seconds]\n", argv[0]);
        return 1;
    }
    const int note = argc > 2 ? std::atoi(argv[2]) : 57;
    const double ratio = argc > 3 ? std::atof(argv[3]) : 1.0;
    const float index = argc > 4 ? static_cast<float>(std::atof(argv[4])) : 2.0f;
    const double seconds = argc > 5 ? std::atof(argv[5]) : 2.0;
    constexpr int kSampleRate = 48000;

    fmsynth::Engine engine;
    engine.prepare(kSampleRate);
    engine.setModulatorRatio(ratio);
    engine.setModulationIndex(index);

    const auto total = static_cast<size_t>(seconds * kSampleRate);
    const size_t noteOffAt = total * 3 / 4;
    std::vector<float> samples(total);
    engine.noteOn(note, 1.0f);
    engine.process(samples.data(), static_cast<int>(noteOffAt));
    engine.noteOff(note);
    engine.process(samples.data() + noteOffAt, static_cast<int>(total - noteOffAt));

    if (!writeWav(argv[1], samples, kSampleRate)) {
        std::fprintf(stderr, "could not write %s\n", argv[1]);
        return 1;
    }
    std::printf("wrote %s (%zu samples)\n", argv[1], samples.size());
    return 0;
}
