#include "AudioAnalyzer.h"

#include <algorithm>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/samplefmt.h>
}

AudioAnalyzer::AudioAnalyzer() = default;

AudioAnalyzer::~AudioAnalyzer() {
    Cancel();
}

void AudioAnalyzer::AnalyzeAsync(const std::wstring& filePath, AnalysisCallback callback) {
    Cancel();
    stopRequested_ = false;
    worker_ = std::thread(&AudioAnalyzer::AnalyzeWorker, this, filePath, std::move(callback));
}

void AudioAnalyzer::Cancel() {
    stopRequested_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

AudioAnalyzer::WaveformData AudioAnalyzer::GetWaveform() const {
    std::lock_guard lock(mutex_);
    return waveform_;
}

double AudioAnalyzer::GetDurationSec() const {
    std::lock_guard lock(mutex_);
    return durationSec_;
}

void AudioAnalyzer::AnalyzeWorker(std::wstring filePath, AnalysisCallback callback) {
    std::string utf8Path(filePath.begin(), filePath.end());

    AVFormatContext* formatContext = nullptr;
    if (avformat_open_input(&formatContext, utf8Path.c_str(), nullptr, nullptr) < 0) {
        callback(false);
        return;
    }

    auto formatGuard = std::unique_ptr<AVFormatContext, void(*)(AVFormatContext*)>(formatContext, [](AVFormatContext* c){ if (c) avformat_close_input(&c); });

    if (avformat_find_stream_info(formatContext, nullptr) < 0) {
        callback(false);
        return;
    }

    const int audioStream = av_find_best_stream(formatContext, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioStream < 0) {
        callback(false);
        return;
    }

    AVStream* stream = formatContext->streams[audioStream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        callback(false);
        return;
    }

    AVCodecContext* codecContext = avcodec_alloc_context3(codec);
    if (!codecContext) {
        callback(false);
        return;
    }
    auto codecGuard = std::unique_ptr<AVCodecContext, void(*)(AVCodecContext*)>(codecContext, [](AVCodecContext* c){ if (c) avcodec_free_context(&c); });

    if (avcodec_parameters_to_context(codecContext, stream->codecpar) < 0 || avcodec_open2(codecContext, codec, nullptr) < 0) {
        callback(false);
        return;
    }

    constexpr int samplesPerBucket = 2048;
    std::vector<std::pair<float, float>> result;

    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    if (!packet || !frame) {
        if (packet) av_packet_free(&packet);
        if (frame) av_frame_free(&frame);
        callback(false);
        return;
    }

    auto packetGuard = std::unique_ptr<AVPacket, void(*)(AVPacket*)>(packet, [](AVPacket* p){ if (p) av_packet_free(&p); });
    auto frameGuard = std::unique_ptr<AVFrame, void(*)(AVFrame*)>(frame, [](AVFrame* f){ if (f) av_frame_free(&f); });

    float localMin = 1.0f;
    float localMax = -1.0f;
    int bucketCount = 0;

    auto consumeFrame = [&](AVFrame* frm) {
        if (frm->format != AV_SAMPLE_FMT_FLTP && frm->format != AV_SAMPLE_FMT_FLT) {
            return;
        }

        for (int i = 0; i < frm->nb_samples; ++i) {
            float sample = 0.0f;
            if (frm->format == AV_SAMPLE_FMT_FLTP) {
                sample = reinterpret_cast<float*>(frm->extended_data[0])[i];
            } else {
                sample = reinterpret_cast<float*>(frm->extended_data[0])[i * frm->ch_layout.nb_channels];
            }

            localMin = std::min(localMin, sample);
            localMax = std::max(localMax, sample);
            ++bucketCount;

            if (bucketCount >= samplesPerBucket) {
                result.emplace_back(localMin, localMax);
                localMin = 1.0f;
                localMax = -1.0f;
                bucketCount = 0;
            }
        }
    };

    while (!stopRequested_ && av_read_frame(formatContext, packet) >= 0) {
        if (packet->stream_index == audioStream) {
            if (avcodec_send_packet(codecContext, packet) == 0) {
                while (avcodec_receive_frame(codecContext, frame) == 0) {
                    consumeFrame(frame);
                    av_frame_unref(frame);
                }
            }
        }
        av_packet_unref(packet);
    }

    if (bucketCount > 0) {
        result.emplace_back(localMin, localMax);
    }

    {
        std::lock_guard lock(mutex_);
        waveform_ = std::move(result);
        if (stream->duration > 0) {
            durationSec_ = stream->duration * av_q2d(stream->time_base);
        } else {
            durationSec_ = 0.0;
        }
    }

    callback(!stopRequested_);
}
