#include "AudioFile.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "../third_party/dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "../third_party/dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third_party/dr_mp3.h"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
#undef L
#undef C
#undef R
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace PolyGlide {

namespace {

constexpr double kMaxSeconds = 30.0;
constexpr std::uintmax_t kMaxFileSize = 512u << 20;
constexpr size_t kLongestSingleCycle = 4096;       // files up to this length are taken as one cycle

// read (buffer, frames) returns the number of frames it has read, interleaved
template <typename Read>
std::vector<float> readFirstChannel(unsigned channels, double sampleRate, Read read)
{
    std::vector<float> out;
    if (channels == 0 || channels > 64 || !(sampleRate > 0) || sampleRate > 1.0e6)
        return out;
    const auto limit = static_cast<size_t>(kMaxSeconds * sampleRate);
    std::vector<float> block(4096 * static_cast<size_t>(channels));
    while (out.size() < limit)
    {
        const auto frames = static_cast<size_t>(read(block.data(), 4096));
        for (size_t i = 0; i < frames; ++i)
            out.push_back(std::isfinite(block[i * channels]) ? block[i * channels] : 0.0f);
        if (frames == 0)
            break;
    }
    return out;
}

} // namespace

std::vector<float> readAudioFile(const std::string& utf8Path, double& sampleRate)
{
    std::error_code error;
    const auto path = std::filesystem::u8path(utf8Path);
    const auto size = std::filesystem::file_size(path, error);
    if (error || size < 16 || size > kMaxFileSize)
        return {};
    std::ifstream file(path, std::ios::binary);
    std::vector<char> data(static_cast<size_t>(size));
    if (!file.read(data.data(), static_cast<std::streamsize>(data.size())))
        return {};

    std::vector<float> out;
    // The content decides, not the ending of the name. MP3 comes last because it has no clear mark.
    drwav wav;
    if (drwav_init_memory(&wav, data.data(), data.size(), nullptr))
    {
        sampleRate = wav.sampleRate;
        out = readFirstChannel(wav.channels, sampleRate, [&](float* b, int n) { return drwav_read_pcm_frames_f32(&wav, static_cast<drwav_uint64>(n), b); });
        drwav_uninit(&wav);
        return out;
    }
    if (auto* flac = drflac_open_memory(data.data(), data.size(), nullptr))
    {
        sampleRate = flac->sampleRate;
        out = readFirstChannel(flac->channels, sampleRate, [&](float* b, int n) { return drflac_read_pcm_frames_f32(flac, static_cast<drflac_uint64>(n), b); });
        drflac_close(flac);
        return out;
    }
    if (std::equal(data.begin(), data.begin() + 4, "OggS"))
    {
        if (auto* ogg = stb_vorbis_open_memory(reinterpret_cast<const unsigned char*>(data.data()), static_cast<int>(data.size()), nullptr, nullptr))
        {
            const auto info = stb_vorbis_get_info(ogg);
            sampleRate = info.sample_rate;
            out = readFirstChannel(static_cast<unsigned>(info.channels), sampleRate, [&](float* b, int n) { return stb_vorbis_get_samples_float_interleaved(ogg, info.channels, b, n * info.channels); });
            stb_vorbis_close(ogg);
        }
        return out;
    }
    const bool tagged = std::equal(data.begin(), data.begin() + 3, "ID3");
    const bool framed = static_cast<unsigned char>(data[0]) == 0xff && (static_cast<unsigned char>(data[1]) & 0xe0) == 0xe0;
    drmp3 mp3;
    if ((tagged || framed) && drmp3_init_memory(&mp3, data.data(), data.size(), nullptr))
    {
        sampleRate = mp3.sampleRate;
        out = readFirstChannel(mp3.channels, sampleRate, [&](float* b, int n) { return drmp3_read_pcm_frames_f32(&mp3, static_cast<drmp3_uint64>(n), b); });
        drmp3_uninit(&mp3);
    }
    return out;
}

std::vector<float> singleCycle(std::vector<float> s, double sampleRate)
{
    if (s.size() <= kLongestSingleCycle)
        return s;

    // Notes from about 40 to 1500 Hz
    const auto shortest = static_cast<size_t>(std::max(8.0, sampleRate / 1500.0));
    const auto longest = std::min(static_cast<size_t>(sampleRate / 40.0), s.size() / 4);
    const size_t window = longest * 2, span = window + longest;
    if (longest <= shortest + 2)
        return {};

    // Where it sounds loudest, a little after the attack
    size_t start = 0;
    double loudest = -1;
    for (size_t at = 0; at + span + 2 < s.size(); at += window / 2)
    {
        double sum = 0;
        for (size_t i = 0; i < window; ++i) sum += static_cast<double>(s[at + i]) * s[at + i];
        if (sum > loudest * 1.05) { loudest = sum; start = at; }
    }
    if (loudest <= 1.0e-9)
        return {};
    start = std::min(start + window / 2, s.size() - span - 2);

    // How well the sound matches itself after a delay (McLeod's method); the first clear match is the cycle
    std::vector<double> match(longest + 2, 0.0);
    for (size_t lag = shortest - 1; lag < match.size(); ++lag)
    {
        double product = 0, energy = 1.0e-12;
        for (size_t i = 0; i < window; ++i)
        {
            const double a = s[start + i], b = s[std::min(start + i + lag, s.size() - 1)];
            product += a * b;
            energy += a * a + b * b;
        }
        match[lag] = 2 * product / energy;
    }
    double best = 0;
    size_t cycle = 0;
    std::vector<size_t> peaks;
    for (size_t lag = shortest; lag <= longest; ++lag)
        if (match[lag] > match[lag - 1] && match[lag] >= match[lag + 1])
        {
            peaks.push_back(lag);
            best = std::max(best, match[lag]);
        }
    for (size_t lag : peaks)
        if (match[lag] >= 0.93 * best) { cycle = lag; break; }
    if (cycle == 0 || best < 0.3)
        cycle = std::min<size_t>(longest, 1024);       // noise and speech: any piece will do

    // Begin at a rising zero crossing, one cycle later than the window so that there is something before it
    size_t from = start + cycle;
    for (size_t i = from; i < from + cycle && i + cycle < s.size(); ++i)
        if (s[i - 1] < 0 && s[i] >= 0) { from = i; break; }
    from = std::min(from, s.size() - cycle);
    std::vector<float> out(s.begin() + static_cast<std::ptrdiff_t>(from), s.begin() + static_cast<std::ptrdiff_t>(from + cycle));

    // Blend the end into what came before the beginning
    const size_t blend = std::max<size_t>(4, cycle / 4);
    for (size_t i = 0; i < blend; ++i)
    {
        const float w = static_cast<float>(i + 1) / static_cast<float>(blend + 1);
        const size_t at = cycle - blend + i;
        out[at] = out[at] * (1 - w) + s[from - blend + i] * w;
    }
    float mean = 0;
    for (float v : out) mean += v / static_cast<float>(cycle);
    for (float& v : out) v -= mean;
    return out;
}

} // namespace PolyGlide
