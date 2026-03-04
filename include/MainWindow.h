#pragma once

#include "AudioAnalyzer.h"
#include "Player.h"
#include "WaveformRenderer.h"

#include <d2d1.h>
#include <string>
#include <wrl/client.h>

class MainWindow {
public:
    MainWindow() = default;
    bool Create(HINSTANCE hInstance, int nCmdShow);

private:
    static LRESULT CALLBACK WndProcSetup(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureRenderTarget();
    void DiscardRenderTarget();
    void Paint();

    void OpenFileDialog();
    void OnAnalysisFinished(bool success);
    void HandleClick(float x, float y);

    HWND hwnd_{nullptr};
    Player player_;
    AudioAnalyzer analyzer_;
    WaveformRenderer waveformRenderer_;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> renderTarget_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBg_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushAccent_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushText_;

    D2D1_RECT_F btnOpen_{};
    D2D1_RECT_F btnPlay_{};
    D2D1_RECT_F btnPause_{};
    D2D1_RECT_F btnStop_{};
    D2D1_RECT_F sliderRect_{};
    D2D1_RECT_F waveformRect_{};

    std::wstring loadedFile_;
};
