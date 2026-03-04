#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

class Player {
public:
    enum class State {
        Stopped,
        Playing,
        Paused
    };

    Player();
    ~Player();

    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    bool LoadFile(const std::wstring& filePath);
    void Play();
    void Pause();
    void Stop();
    void Seek(double seconds);

    State GetState() const;
    double GetDurationSec() const;
    double GetPositionSec() const;

private:
    bool DecodeToMemory(const std::wstring& filePath);
    void PlaybackWorker();

    mutable std::mutex mutex_;
    std::vector<int16_t> pcm_;
    uint32_t sampleRate_{44100};
    uint16_t channels_{2};
    double durationSec_{0.0};

    std::thread playbackThread_;
    std::atomic<bool> playbackThreadRunning_{false};
    std::atomic<bool> stopPlaybackThread_{false};

#ifdef _WIN32
    HWAVEOUT waveOut_{nullptr};
#endif
    size_t frameCursor_{0};
    State state_{State::Stopped};
};
