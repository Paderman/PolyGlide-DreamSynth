#pragma once
#include <string>
#include <vector>

namespace PolyGlide {

// First channel of a WAV, AIFF, FLAC, OGG or MP3 file. Reads at most the first 30 seconds. Empty if it cannot be read.
std::vector<float> readAudioFile(const std::string& utf8Path, double& sampleRate);

// The samples an oscillator repeats. Short files hold a single cycle and stay as they are. From a longer
// recording one cycle of its note is cut out, with the ends blended so that it repeats without a click.
std::vector<float> singleCycle(std::vector<float> samples, double sampleRate);

} // namespace PolyGlide
