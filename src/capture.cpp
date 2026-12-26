#include "capture.h"

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <dxgi.h>

#include <utility>
#include <stdexcept>
#include <winrt/Windows.Foundation.Metadata.h>

using Microsoft::WRL::ComPtr;
using namespace winrt;
using namespace Windows::Graphics;
using namespace Windows::Graphics::Capture;
using namespace Windows::Graphics::DirectX;
using namespace Windows::Graphics::DirectX::Direct3D11;
using namespace Windows::Foundation::Metadata;

GraphicsCapture::~GraphicsCapture()
{
    Stop();
}

void GraphicsCapture::Start(HWND targetWindow, ID3D11Device* d3dDevice, HWND notificationWindow)
{
    if (m_running.load())
        throw std::runtime_error("A captura já está em execução.");
    if (!::IsWindow(targetWindow))
        throw std::runtime_error("A janela selecionada não existe mais.");
    if (!d3dDevice)
        throw std::runtime_error("Dispositivo Direct3D inválido.");
    if (!GraphicsCaptureSession::IsSupported())
        throw std::runtime_error("Windows.Graphics.Capture não está disponível neste Windows.");

    if (!::IsWindow(notificationWindow))
        throw std::runtime_error("Janela de notificação inválida.");

    m_notificationWindow.store(notificationWindow);
    m_notificationPending.store(false);
    m_d3dDevice = d3dDevice;

    ComPtr<IDXGIDevice> dxgiDevice;
    HRESULT hr = m_d3dDevice.As(&dxgiDevice);
    if (FAILED(hr))
        winrt::check_hresult(hr);

    winrt::com_ptr<IInspectable> inspectableDevice;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(
        dxgiDevice.Get(), inspectableDevice.put()));
    m_winrtDevice = inspectableDevice.as<IDirect3DDevice>();

    auto interopFactory = winrt::get_activation_factory<
        GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    winrt::check_hresult(interopFactory->CreateForWindow(
        targetWindow,
        winrt::guid_of<GraphicsCaptureItem>(),
        winrt::put_abi(m_item)));

    const SizeInt32 initialSize = m_item.Size();
    if (initialSize.Width <= 0 || initialSize.Height <= 0)
        throw std::runtime_error("A janela selecionada possui dimensões inválidas.");
    m_poolWidth.store(initialSize.Width);
    m_poolHeight.store(initialSize.Height);

    m_framePool = Direct3D11CaptureFramePool::CreateFreeThreaded(
        m_winrtDevice,
        DirectXPixelFormat::B8G8R8A8UIntNormalized,
        2,
        initialSize);

    m_frameArrivedToken = m_framePool.FrameArrived(
        [this](Direct3D11CaptureFramePool const& sender, auto const&) noexcept
        {
            OnFrameArrived(sender);
        });

    m_session = m_framePool.CreateCaptureSession(m_item);
    // This property was added in Windows 10 version 2004. On older supported
    // WGC systems, leave the platform default unchanged.
    if (ApiInformation::IsPropertyPresent(
        L"Windows.Graphics.Capture.GraphicsCaptureSession",
        L"IsCursorCaptureEnabled"))
    {
        m_session.IsCursorCaptureEnabled(false);
    }
    m_running.store(true);
    m_session.StartCapture();
}

void GraphicsCapture::Stop() noexcept
{
    m_running.store(false);

    try
    {
        if (m_framePool)
            m_framePool.FrameArrived(m_frameArrivedToken);
    }
    catch (...) {}

    try
    {
        if (m_session)
            m_session.Close();
    }
    catch (...) {}

    try
    {
        if (m_framePool)
            m_framePool.Close();
    }
    catch (...) {}

    m_session = nullptr;
    m_framePool = nullptr;
    m_item = nullptr;
    m_winrtDevice = nullptr;
    m_d3dDevice.Reset();
    m_poolWidth.store(0);
    m_poolHeight.store(0);
    m_notificationWindow.store(nullptr);
    m_notificationPending.store(false);

    {
        std::scoped_lock lock(m_frameMutex);
        m_latestFrame.Reset();
        m_pendingSize.reset();
    }
}

ComPtr<ID3D11Texture2D> GraphicsCapture::TakeLatestFrame()
{
    std::scoped_lock lock(m_frameMutex);
    ComPtr<ID3D11Texture2D> result = std::move(m_latestFrame);
    m_latestFrame.Reset();
    return result;
}

void GraphicsCapture::ApplyPendingResize()
{
    std::optional<SizeInt32> pendingSize;
    {
        std::scoped_lock lock(m_frameMutex);
        pendingSize = m_pendingSize;
        m_pendingSize.reset();
    }

    if (!pendingSize || !m_framePool || !m_winrtDevice)
        return;

    const SizeInt32 newSize = *pendingSize;
    if (newSize.Width <= 0 || newSize.Height <= 0)
        return;

    m_framePool.Recreate(
        m_winrtDevice,
        DirectXPixelFormat::B8G8R8A8UIntNormalized,
        2,
        newSize);
    m_poolWidth.store(newSize.Width);
    m_poolHeight.store(newSize.Height);

    {
        std::scoped_lock lock(m_frameMutex);
        m_latestFrame.Reset();
    }
}

void GraphicsCapture::NotifyFrameReady() noexcept
{
    HWND target = m_notificationWindow.load();
    if (!target || m_notificationPending.exchange(true))
        return;

    if (!PostMessageW(target, WM_ARS1_FRAME_READY, 0, 0))
        m_notificationPending.store(false);
}

void GraphicsCapture::OnFrameArrived(
    Direct3D11CaptureFramePool const& sender) noexcept
{
    if (!m_running.load())
        return;

    try
    {
        auto frame = sender.TryGetNextFrame();
        if (!frame)
            return;

        const SizeInt32 contentSize = frame.ContentSize();
        auto access = frame.Surface().as<IDirect3DDxgiInterfaceAccess>();
        ComPtr<ID3D11Texture2D> texture;
        winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(&texture)));

        // m_latestFrame is a single replaceable slot; stale frames are dropped.
        {
            std::scoped_lock lock(m_frameMutex);
            if (contentSize.Width != m_poolWidth.load() || contentSize.Height != m_poolHeight.load())
                m_pendingSize = contentSize;
            else
                m_latestFrame = std::move(texture);
        }
        NotifyFrameReady();
    }
    catch (...)
    {
        // Capture callbacks run on a WinRT worker thread; never allow exceptions to escape it.
    }
}
