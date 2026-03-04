#include "Player.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace {
constexpr size_t kFramesPerChunk = 4096;

std::string NarrowPath(const std::wstring& ws) {
#ifdef _WIN32
    if (ws.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, out.data(), size, nullptr, nullptr);
    return out;
#else
    return std::string(ws.begin(), ws.end());
#endif
}
}

Player::Player() = default;

Player::~Player() {
    Stop();
}

bool Player::LoadFile(const std::wstring& filePath) {
    Stop();

    if (!DecodeToMemory(filePath)) {
        return false;
    }

#ifdef _WIN32
    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = channels_;
    wfx.nSamplesPerSec = sampleRate_;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = static_cast<WORD>((wfx.nChannels * wfx.wBitsPerSample) / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    if (waveOutOpen(&waveOut_, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        waveOut_ = nullptr;
        return false;
    }
#endif

    frameCursor_ = 0;
    state_ = State::Stopped;
    return true;
}

void Player::Play() {
    std::lock_guard lock(mutex_);
#ifdef _WIN32
    if (!waveOut_ || pcm_.empty()) {
#else
    if (pcm_.empty()) {
#endif
        return;
    }

    if (state_ == State::Playing) {
        return;
    }

    state_ = State::Playing;
    if (!playbackThreadRunning_) {
        stopPlaybackThread_ = false;
        playbackThreadRunning_ = true;
        playbackThread_ = std::thread(&Player::PlaybackWorker, this);
    }
}

void Player::Pause() {
    std::lock_guard lock(mutex_);
    state_ = State::Paused;
}

void Player::Stop() {
    stopPlaybackThread_ = true;
    if (playbackThread_.joinable()) {
        playbackThread_.join();
    }
    playbackThreadRunning_ = false;

    std::lock_guard lock(mutex_);
#ifdef _WIN32
    if (waveOut_) {
        waveOutReset(waveOut_);
        waveOutClose(waveOut_);
        waveOut_ = nullptr;
    }
#endif
    frameCursor_ = 0;
    state_ = State::Stopped;
}

void Player::Seek(double seconds) {
    std::lock_guard lock(mutex_);
    if (pcm_.empty() || durationSec_ <= 0.0) {
        return;
    }

    const auto targetFrame = static_cast<size_t>(std::clamp(seconds / durationSec_, 0.0, 1.0) * (pcm_.size() / channels_));
    frameCursor_ = targetFrame;
#ifdef _WIN32
    if (waveOut_) {
        waveOutReset(waveOut_);
    }
#endif
}

Player::State Player::GetState() const {
    std::lock_guard lock(mutex_);
    return state_;
}

double Player::GetDurationSec() const {
    std::lock_guard lock(mutex_);
    return durationSec_;
}

double Player::GetPositionSec() const {
    std::lock_guard lock(mutex_);
    if (sampleRate_ == 0) {
        return 0.0;
    }
    return static_cast<double>(frameCursor_) / static_cast<double>(sampleRate_);
}

bool Player::DecodeToMemory(const std::wstring& filePath) {
    const std::string utf8Path = NarrowPath(filePath);

    AVFormatContext* formatContext = nullptr;
    if (avformat_open_input(&formatContext, utf8Path.c_str(), nullptr, nullptr) < 0) {
        return false;
    }

    auto formatGuard = std::unique_ptr<AVFormatContext, void(*)(AVFormatContext*)>(formatContext, [](AVFormatContext* c){ if (c) avformat_close_input(&c); });

    if (avformat_find_stream_info(formatContext, nullptr) < 0) {
        return false;
    }

    const int audioStream = av_find_best_stream(formatContext, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioStream < 0) {
        return false;
    }

    AVStream* stream = formatContext->streams[audioStream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        return false;
    }

    AVCodecContext* codecContext = avcodec_alloc_context3(codec);
    if (!codecContext) {
        return false;
    }
    auto codecGuard = std::unique_ptr<AVCodecContext, void(*)(AVCodecContext*)>(codecContext, [](AVCodecContext* c){ if (c) avcodec_free_context(&c); });

    if (avcodec_parameters_to_context(codecContext, stream->codecpar) < 0 || avcodec_open2(codecContext, codec, nullptr) < 0) {
        return false;
    }

    SwrContext* swr = nullptr;
    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, 2);
    swr_alloc_set_opts2(&swr, &outLayout, AV_SAMPLE_FMT_S16, 44100, &codecContext->ch_layout, codecContext->sample_fmt, codecContext->sample_rate, 0, nullptr);

    auto swrGuard = std::unique_ptr<SwrContext, void(*)(SwrContext*)>(swr, [](SwrContext* s){ if (s) swr_free(&s); });
    if (!swr || swr_init(swr) < 0) {
        av_channel_layout_uninit(&outLayout);
        return false;
    }

    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    if (!packet || !frame) {
        av_channel_layout_uninit(&outLayout);
        if (packet) av_packet_free(&packet);
        if (frame) av_frame_free(&frame);
        return false;
    }
    auto packetGuard = std::unique_ptr<AVPacket, void(*)(AVPacket*)>(packet, [](AVPacket* p){ if (p) av_packet_free(&p); });
    auto frameGuard = std::unique_ptr<AVFrame, void(*)(AVFrame*)>(frame, [](AVFrame* f){ if (f) av_frame_free(&f); });

    std::vector<int16_t> decoded;

    auto decodePending = [&](AVCodecContext* ctx, AVFrame* frm) {
        while (avcodec_receive_frame(ctx, frm) == 0) {
            const int outSamples = av_rescale_rnd(swr_get_delay(swr, ctx->sample_rate) + frm->nb_samples, 44100, ctx->sample_rate, AV_ROUND_UP);
            std::vector<int16_t> temp(static_cast<size_t>(outSamples) * 2);
            uint8_t* outData[1] = {reinterpret_cast<uint8_t*>(temp.data())};
            const int converted = swr_convert(swr, outData, outSamples, const_cast<const uint8_t**>(frm->extended_data), frm->nb_samples);
            if (converted > 0) {
                temp.resize(static_cast<size_t>(converted) * 2);
                decoded.insert(decoded.end(), temp.begin(), temp.end());
            }
            av_frame_unref(frm);
        }
    };

    while (av_read_frame(formatContext, packet) >= 0) {
        if (packet->stream_index == audioStream && avcodec_send_packet(codecContext, packet) == 0) {
            decodePending(codecContext, frame);
        }
        av_packet_unref(packet);
    }
    avcodec_send_packet(codecContext, nullptr);
    decodePending(codecContext, frame);
    av_channel_layout_uninit(&outLayout);

    std::lock_guard lock(mutex_);
    pcm_ = std::move(decoded);
    sampleRate_ = 44100;
    channels_ = 2;
    durationSec_ = pcm_.empty() ? 0.0 : static_cast<double>(pcm_.size() / channels_) / static_cast<double>(sampleRate_);
    return !pcm_.empty();
}

void Player::PlaybackWorker() {
    while (!stopPlaybackThread_) {
        State localState;
        {
            std::lock_guard lock(mutex_);
            localState = state_;
        }

        if (localState != State::Playing) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
            continue;
        }

#ifdef _WIN32
        std::vector<int16_t> chunk;
        {
            std::lock_guard lock(mutex_);
            const size_t totalFrames = pcm_.size() / channels_;
            if (frameCursor_ >= totalFrames) {
                state_ = State::Stopped;
                frameCursor_ = 0;
                continue;
            }

            const size_t frames = std::min(kFramesPerChunk, totalFrames - frameCursor_);
            chunk.resize(frames * channels_);
            std::memcpy(chunk.data(), pcm_.data() + frameCursor_ * channels_, chunk.size() * sizeof(int16_t));
            frameCursor_ += frames;
        }

        WAVEHDR hdr{};
        hdr.lpData = reinterpret_cast<LPSTR>(chunk.data());
        hdr.dwBufferLength = static_cast<DWORD>(chunk.size() * sizeof(int16_t));
        if (waveOutPrepareHeader(waveOut_, &hdr, sizeof(hdr)) != MMSYSERR_NOERROR) {
            continue;
        }
        if (waveOutWrite(waveOut_, &hdr, sizeof(hdr)) != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(waveOut_, &hdr, sizeof(hdr));
            continue;
        }
        while (!(hdr.dwFlags & WHDR_DONE) && !stopPlaybackThread_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        waveOutUnprepareHeader(waveOut_, &hdr, sizeof(hdr));
#else
        {
            std::lock_guard lock(mutex_);
            const size_t totalFrames = pcm_.size() / channels_;
            if (frameCursor_ >= totalFrames) {
                state_ = State::Stopped;
                frameCursor_ = 0;
                continue;
            }
            const size_t frames = std::min(kFramesPerChunk, totalFrames - frameCursor_);
            frameCursor_ += frames;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(1000.0 * kFramesPerChunk / std::max(1u, sampleRate_))));
#endif
    }
}
