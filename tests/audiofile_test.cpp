// Checks reading audio files and cutting out a cycle.   audiofile_test FOLDER [damaged]
#include "../src/AudioFile.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
using namespace PolyGlide;
int main(int argc, char** argv)
{
    int bad = 0;
    std::vector<std::filesystem::path> files;
    for (auto& e : std::filesystem::directory_iterator(argc > 1 ? argv[1] : ".")) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (auto& f : files)
    {
        double rate = 0;
        const auto s = readAudioFile(f.u8string(), rate);
        const auto c = singleCycle(s, rate);
        float step = 0, inside = 0, peak = 0;
        for (size_t i = 1; i < c.size(); ++i) { inside = std::max(inside, std::abs(c[i] - c[i - 1])); peak = std::max(peak, std::abs(c[i])); }
        if (!c.empty()) step = std::abs(c.front() - c.back());
        std::printf("%-28s %7zu frames %6.0f Hz  cycle %5zu = %7.1f Hz  seam %.3f, largest step %.3f, peak %.2f\n", f.filename().u8string().c_str(), s.size(), rate, c.size(), c.empty() ? 0 : rate / static_cast<double>(c.size()), step, inside, peak);
        if (step > inside * 1.5f + 0.01f) { ++bad; std::puts("  FAILED: click"); }
        // damaged copies must not crash
        std::ifstream in(f, std::ios::binary);
        const std::string whole((std::istreambuf_iterator<char>(in)), {});
        const auto t = std::filesystem::temp_directory_path() / "polyglide_damaged";
        std::srand(1);
        for (int k = 0; k < 60 && !whole.empty(); ++k)
        {
            auto d = whole;
            if (k % 3 == 0) d.resize(static_cast<size_t>(std::rand()) % d.size());
            for (int j = 0; j < k; ++j) if (!d.empty()) d[static_cast<size_t>(std::rand()) % (k % 2 ? std::min<size_t>(d.size(), 200) : d.size())] = static_cast<char>(std::rand());
            std::ofstream(t, std::ios::binary) << d;
            double r = 0; const auto x = readAudioFile(t.u8string(), r); if (r > 0) singleCycle(x, r);
        }
        std::filesystem::remove(t);
    }
    std::printf("%d failure(s)\n", bad);
    return bad != 0;
}
