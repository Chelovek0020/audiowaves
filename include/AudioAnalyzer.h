#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

class AudioAnalyzer {
public:
    using WaveformData = std::vector<std::pair<float, float>>;
    using AnalysisCallback = std::function<void(bool)>;

    AudioAnalyzer();
    ~AudioAnalyzer();

    AudioAnalyzer(const AudioAnalyzer&) = delete;
    AudioAnalyzer& operator=(const AudioAnalyzer&) = delete;

    void AnalyzeAsync(const std::wstring& filePath, AnalysisCallback callback);
    void Cancel();

    WaveformData GetWaveform() const;
    double GetDurationSec() const;

private:
    void AnalyzeWorker(std::wstring filePath, AnalysisCallback callback);

    mutable std::mutex mutex_;
    std::thread worker_;
    std::atomic<bool> stopRequested_{false};
    WaveformData waveform_;
    double durationSec_{0.0};
};
