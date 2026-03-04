#include "MainWindow.h"

#include <algorithm>
#include <commdlg.h>
#include <d2d1helper.h>
#include <string_view>
#include <windowsx.h>

namespace {
constexpr UINT kUiTimerId = 10;
constexpr UINT kUiTimerMs = 16;

bool PointInRect(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}
}

bool MainWindow::Create(HINSTANCE hInstance, int nCmdShow) {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), reinterpret_cast<void**>(d2dFactory_.GetAddressOf())))) {
        return false;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = &MainWindow::WndProcSetup;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"AudioWavesMainWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);

    RegisterClassW(&wc);

    hwnd_ = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"AudioWaves (Win32 + Direct2D + FFmpeg)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1200,
        700,
        nullptr,
        nullptr,
        hInstance,
        this);

    if (!hwnd_) {
        return false;
    }

    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);
    SetTimer(hwnd_, kUiTimerId, kUiTimerMs, nullptr);
    return true;
}

LRESULT CALLBACK MainWindow::WndProcSetup(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = reinterpret_cast<MainWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&MainWindow::WndProcThunk));
        self->hwnd_ = hwnd;
        return self->HandleMessage(msg, wParam, lParam);
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK MainWindow::WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->HandleMessage(msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MainWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        if (renderTarget_) {
            const auto width = LOWORD(lParam);
            const auto height = HIWORD(lParam);
            renderTarget_->Resize(D2D1::SizeU(width, height));
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_PAINT:
        Paint();
        return 0;

    case WM_TIMER:
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
        HandleClick(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
        return 0;

    case WM_APP + 1:
        OnAnalysisFinished(wParam == 1);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd_, kUiTimerId);
        analyzer_.Cancel();
        player_.Stop();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

void MainWindow::EnsureRenderTarget() {
    if (renderTarget_) {
        return;
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);

    d2dFactory_->CreateHwndRenderTarget(
        D2D1::RenderTargetProperties(),
        D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top)),
        &renderTarget_);

    if (renderTarget_) {
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.08f, 0.1f, 1.0f), &brushBg_);
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0.15f, 0.7f, 0.95f, 1.0f), &brushAccent_);
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0.9f, 0.9f, 0.95f, 1.0f), &brushText_);
    }
}

void MainWindow::DiscardRenderTarget() {
    brushBg_.Reset();
    brushAccent_.Reset();
    brushText_.Reset();
    renderTarget_.Reset();
}

void MainWindow::Paint() {
    PAINTSTRUCT ps{};
    BeginPaint(hwnd_, &ps);

    EnsureRenderTarget();
    if (!renderTarget_) {
        EndPaint(hwnd_, &ps);
        return;
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float width = static_cast<float>(rc.right - rc.left);
    const float height = static_cast<float>(rc.bottom - rc.top);

    btnOpen_ = D2D1::RectF(20, 20, 140, 60);
    btnPlay_ = D2D1::RectF(160, 20, 260, 60);
    btnPause_ = D2D1::RectF(280, 20, 380, 60);
    btnStop_ = D2D1::RectF(400, 20, 500, 60);

    sliderRect_ = D2D1::RectF(20, 80, width - 20, 110);
    waveformRect_ = D2D1::RectF(20, 130, width - 20, height - 20);

    renderTarget_->BeginDraw();
    renderTarget_->Clear(D2D1::ColorF(0.06f, 0.06f, 0.08f, 1.0f));

    renderTarget_->FillRectangle(btnOpen_, brushAccent_.Get());
    renderTarget_->FillRectangle(btnPlay_, brushAccent_.Get());
    renderTarget_->FillRectangle(btnPause_, brushAccent_.Get());
    renderTarget_->FillRectangle(btnStop_, brushAccent_.Get());

    renderTarget_->DrawRectangle(sliderRect_, brushText_.Get(), 1.0f);
    const double duration = std::max(0.001, player_.GetDurationSec());
    const double ratio = player_.GetPositionSec() / duration;
    const float sliderX = sliderRect_.left + static_cast<float>(ratio) * (sliderRect_.right - sliderRect_.left);
    renderTarget_->DrawLine(
        D2D1::Point2F(sliderX, sliderRect_.top),
        D2D1::Point2F(sliderX, sliderRect_.bottom),
        brushAccent_.Get(),
        3.0f);

    renderTarget_->DrawRectangle(waveformRect_, brushText_.Get(), 1.0f);
    waveformRenderer_.Render(renderTarget_.Get(), waveformRect_, ratio);

    if (FAILED(renderTarget_->EndDraw())) {
        DiscardRenderTarget();
    }

    EndPaint(hwnd_, &ps);
}

void MainWindow::OpenFileDialog() {
    wchar_t filePath[MAX_PATH] = {};

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"Media files\0*.mp3;*.wav;*.flac;*.mp4;*.mkv\0All files\0*.*\0";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) {
        return;
    }

    loadedFile_ = filePath;

    if (player_.LoadFile(loadedFile_)) {
        analyzer_.AnalyzeAsync(loadedFile_, [this](bool success) {
            PostMessageW(hwnd_, WM_APP + 1, success ? 1 : 0, 0);
        });
    }
}

void MainWindow::OnAnalysisFinished(bool success) {
    if (!success) {
        return;
    }
    waveformRenderer_.SetWaveform(analyzer_.GetWaveform());
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::HandleClick(float x, float y) {
    if (PointInRect(btnOpen_, x, y)) {
        OpenFileDialog();
        return;
    }
    if (PointInRect(btnPlay_, x, y)) {
        player_.Play();
        return;
    }
    if (PointInRect(btnPause_, x, y)) {
        player_.Pause();
        return;
    }
    if (PointInRect(btnStop_, x, y)) {
        player_.Stop();
        return;
    }

    if (PointInRect(sliderRect_, x, y) || PointInRect(waveformRect_, x, y)) {
        const float left = PointInRect(sliderRect_, x, y) ? sliderRect_.left : waveformRect_.left;
        const float right = PointInRect(sliderRect_, x, y) ? sliderRect_.right : waveformRect_.right;
        const double ratio = std::clamp((x - left) / (right - left), 0.0f, 1.0f);
        player_.Seek(player_.GetDurationSec() * ratio);
    }
}
