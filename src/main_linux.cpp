#include "AudioAnalyzer.h"
#include "Player.h"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "Usage: audiowaves <media-file>\n";
        return 1;
    }

    std::string pathUtf8 = argv[1];
    std::wstring path(pathUtf8.begin(), pathUtf8.end());

    Player player;
    if (!player.LoadFile(path)) {
        std::cerr << "Failed to decode file: " << pathUtf8 << "\n";
        return 2;
    }

    AudioAnalyzer analyzer;
    analyzer.AnalyzeAsync(path, [](bool ok) {
        std::cout << (ok ? "Waveform analysis complete\n" : "Waveform analysis failed\n");
    });
    analyzer.Cancel();

    std::cout << "Decoded duration: " << player.GetDurationSec() << " sec\n";
    std::cout << "Linux build currently runs in CLI verification mode (decode/analyze/seek simulation).\n";
    return 0;
}
