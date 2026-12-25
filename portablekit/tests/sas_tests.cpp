// The SAS mixer's two resamplers: straight lines between samples, and the
// filtered one a profile asks for (smooth_voices). No kernel, no game.

#include "audio/sas_core.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, const char *what) {
    std::printf("%s %s\n", condition ? "ok  " : "FAIL", what);
    if (!condition) ++g_failures;
}

constexpr std::uint32_t kAddress = 0x08800000u;
constexpr std::uint32_t kSamples = 8'192u;
constexpr double kPi = 3.14159265358979323846;

// The strength of one frequency (in cycles per output sample), left channel.
double tone(const std::vector<std::int16_t> &mix, std::size_t from, std::size_t count, double frequency) {
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(count));
        const double value = window * mix[(from + i) * 2u];
        re += value * std::cos(2.0 * kPi * frequency * static_cast<double>(i));
        im += value * std::sin(2.0 * kPi * frequency * static_cast<double>(i));
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(count);
}

std::vector<std::int16_t> render(portablekit::audio::SasCore &core, const psprecomp::GuestMemory &memory, std::size_t grains) {
    std::vector<std::int16_t> mix(grains * 256u * 2u);
    for (std::size_t grain = 0; grain < grains; ++grain) core.render(memory, mix.data() + grain * 512u, 256u);
    return mix;
}

int largest_step(const std::vector<std::int16_t> &mix, std::size_t from, std::size_t to) {
    int largest = 0;
    for (std::size_t i = from; i < to; ++i) largest = std::max(largest, std::abs(mix[(i + 1u) * 2u] - mix[i * 2u]));
    return largest;
}

} // namespace

int main() {
    using portablekit::audio::SasCore;
    psprecomp::GuestMemory memory;
    std::uint8_t *data = memory.raw_pointer(kAddress, kSamples * 2u);
    const auto put = [&](auto value_at) {
        for (std::uint32_t i = 0; i < kSamples; ++i) {
            const auto value = static_cast<std::uint16_t>(static_cast<std::int16_t>(value_at(i)));
            data[i * 2u] = static_cast<std::uint8_t>(value);
            data[i * 2u + 1u] = static_cast<std::uint8_t>(value >> 8u);
        }
    };
    const auto start = [&](SasCore &core, bool smooth, std::uint32_t pitch, std::int32_t volume, std::int32_t loop) {
        core.init(256u, 32u, 0u);
        core.set_smooth(smooth);
        core.set_voice_pcm(0u, kAddress, kSamples * 2u, loop);
        core.set_pitch(0u, pitch);
        core.set_volume(0u, volume, volume);
        core.key_on(0u);
    };

    // A tone at a quarter of the source's rate, played at an eighth of the
    // output rate: it belongs at 1/32 and its first mirror image at 3/32.
    put([](std::uint32_t i) { return std::lround(8000.0 * std::sin(kPi * i / 2.0 + 0.3)); });
    SasCore plain, smooth;
    start(plain, false, 0x200u, 0x1000, 0);
    start(smooth, true, 0x200u, 0x1000, 0);
    const auto rough = render(plain, memory, 40u);
    const auto clean = render(smooth, memory, 40u);
    const double image_rough = tone(rough, 1024u, 8192u, 3.0 / 32.0) / tone(rough, 1024u, 8192u, 1.0 / 32.0);
    const double image_clean = tone(clean, 1024u, 8192u, 3.0 / 32.0) / tone(clean, 1024u, 8192u, 1.0 / 32.0);
    check(image_rough > 0.05, "straight lines leave the mirror image");
    check(image_clean < 0.001, "the filter stops the mirror image");
    check(tone(clean, 1024u, 8192u, 1.0 / 32.0) > tone(rough, 1024u, 8192u, 1.0 / 32.0) * 0.95, "the tone itself passes");

    // A constant level brought in from silence while the voice plays.
    put([](std::uint32_t) { return 16000; });
    start(plain, false, 0x1000u, 0, 0);
    start(smooth, true, 0x1000u, 0, 0);
    check(largest_step(render(smooth, memory, 2u), 0u, 511u) == 0, "no volume is silence");
    static_cast<void>(render(plain, memory, 2u));
    plain.set_volume(0u, 0x1000, 0x1000);
    smooth.set_volume(0u, 0x1000, 0x1000);
    const auto stepped = render(plain, memory, 2u);
    const auto glided = render(smooth, memory, 2u);
    check(stepped[0] >= 15999, "without it the volume steps");
    check(glided[0] < 200 && largest_step(glided, 0u, 511u) < 200, "the volume glides");
    check(glided[255u * 2u] == 16000 && glided[511u * 2u] == 16000, "and arrives by the end of the grain");

    // A volume set before the key on is there from the first sample.
    start(smooth, true, 0x1000u, 0x1000, 0);
    check(render(smooth, memory, 1u)[20u * 2u] == 16000, "a new sound starts at its own volume");

    // A sound that does not loop plays to its end and then reports it.
    start(smooth, true, 0x1000u, 0x1000, -1);
    const auto whole = render(smooth, memory, 32u);
    check(whole[(kSamples - 20u) * 2u] == 16000 && (smooth.end_flag() & 1u) == 0u, "the last samples are heard");
    static_cast<void>(render(smooth, memory, 1u));
    check((smooth.end_flag() & 1u) != 0u, "then the voice ends");

    // Above its own rate, and across the change of rate, nothing breaks up.
    start(smooth, true, 0x1000u, 0x1000, 0);
    static_cast<void>(render(smooth, memory, 1u));
    smooth.set_pitch(0u, 0x1800u);
    const auto faster = render(smooth, memory, 4u);
    check(largest_step(faster, 0u, 1023u) <= 1, "a pitch above the sample's own rate joins without a step");

    std::printf("%d failures\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
