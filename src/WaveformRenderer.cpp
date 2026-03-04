#include "WaveformRenderer.h"

#include <algorithm>
#include <utility>

void WaveformRenderer::SetWaveform(AudioAnalyzer::WaveformData data) {
    waveform_ = std::move(data);
    dirty_ = true;
}

void WaveformRenderer::Render(ID2D1HwndRenderTarget* target, const D2D1_RECT_F& rect, double positionRatio) {
    if (!target) {
        return;
    }

    const float width = rect.right - rect.left;
    const float height = rect.bottom - rect.top;
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }

    UpdateCache(width, height);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> waveformBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> playheadBrush;

    target->CreateSolidColorBrush(D2D1::ColorF(0.2f, 0.7f, 1.0f, 1.0f), &waveformBrush);
    target->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.2f, 0.2f, 1.0f), &playheadBrush);

    target->SetTransform(D2D1::Matrix3x2F::Translation(rect.left, rect.top));
    if (cachedGeometry_) {
        target->DrawGeometry(cachedGeometry_.Get(), waveformBrush.Get(), 1.0f);
    }

    const float x = std::clamp(static_cast<float>(positionRatio), 0.0f, 1.0f) * width;
    target->DrawLine(D2D1::Point2F(x, 0.0f), D2D1::Point2F(x, height), playheadBrush.Get(), 2.0f);

    target->SetTransform(D2D1::Matrix3x2F::Identity());
}

void WaveformRenderer::UpdateCache(float width, float height) {
    if (!dirty_ && cachedGeometry_ && cachedWidth_ == width && cachedHeight_ == height) {
        return;
    }

    cachedGeometry_.Reset();
    cachedWidth_ = width;
    cachedHeight_ = height;
    dirty_ = false;

    ID2D1Factory* factory = nullptr;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), reinterpret_cast<void**>(&factory));
    if (!factory) {
        return;
    }

    factory->CreatePathGeometry(&cachedGeometry_);
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (!cachedGeometry_ || FAILED(cachedGeometry_->Open(&sink))) {
        factory->Release();
        return;
    }

    if (!waveform_.empty()) {
        const float midY = height * 0.5f;
        const size_t count = waveform_.size();
        for (size_t i = 0; i < count; ++i) {
            const float x = (static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, count - 1))) * width;
            const float yMin = midY - waveform_[i].second * midY;
            const float yMax = midY - waveform_[i].first * midY;
            sink->BeginFigure(D2D1::Point2F(x, yMin), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(D2D1::Point2F(x, yMax));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        }
    }

    sink->Close();
    factory->Release();
}
