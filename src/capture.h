#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>

#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

inline constexpr UINT WM_ARS1_FRAME_READY = WM_APP + 0x31;

class GraphicsCapture
{
public:
    GraphicsCapture() = default;
    GraphicsCapture(const GraphicsCapture&) = delete;
    GraphicsCapture& operator=(const GraphicsCapture&) = delete;
    ~GraphicsCapture();

    void Start(HWND targetWindow, ID3D11Device* d3dDevice, HWND notificationWindow);
    void Stop() noexcept;
    void ClearNotificationPending() noexcept { m_notificationPending.store(false); }

    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D11Texture2D> TakeLatestFrame();
    void ApplyPendingResize();
    [[nodiscard]] bool IsRunning() const noexcept { return m_running.load(); }

private:
    void OnFrameArrived(
        winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool const& sender) noexcept;
    void NotifyFrameReady() noexcept;

    std::atomic_bool m_running{ false };
    std::atomic_bool m_notificationPending{ false };
    std::atomic<HWND> m_notificationWindow{ nullptr };
    std::mutex m_frameMutex;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_latestFrame;
    std::optional<winrt::Windows::Graphics::SizeInt32> m_pendingSize;

    Microsoft::WRL::ComPtr<ID3D11Device> m_d3dDevice;
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice m_winrtDevice{ nullptr };
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem m_item{ nullptr };
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool m_framePool{ nullptr };
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession m_session{ nullptr };
    winrt::event_token m_frameArrivedToken{};
    std::atomic<std::int32_t> m_poolWidth{ 0 };
    std::atomic<std::int32_t> m_poolHeight{ 0 };
};
