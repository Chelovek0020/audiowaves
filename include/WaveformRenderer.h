#pragma once

#include "AudioAnalyzer.h"

#include <d2d1.h>
#include <wrl/client.h>

class WaveformRenderer {
public:
    void SetWaveform(AudioAnalyzer::WaveformData data);
    void Render(ID2D1HwndRenderTarget* target, const D2D1_RECT_F& rect, double positionRatio);

private:
    void UpdateCache(float width, float height);

    AudioAnalyzer::WaveformData waveform_;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> cachedGeometry_;
    float cachedWidth_{0.0f};
    float cachedHeight_{0.0f};
    bool dirty_{true};
};
