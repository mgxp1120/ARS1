#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

class D3DRenderer
{
public:
    D3DRenderer() = default;
    D3DRenderer(const D3DRenderer&) = delete;
    D3DRenderer& operator=(const D3DRenderer&) = delete;
    ~D3DRenderer();

    void Initialize(HWND outputWindow, UINT width, UINT height);
    void Shutdown() noexcept;
    void Render(ID3D11Texture2D* capturedFrame);

    [[nodiscard]] ID3D11Device* Device() const noexcept { return m_device.Get(); }
    [[nodiscard]] static int SelfTest() noexcept;

private:
    void EnsureInputTexture(UINT width, UINT height, DXGI_FORMAT format);

    HWND m_outputWindow{ nullptr };
    UINT m_outputWidth{ 0 };
    UINT m_outputHeight{ 0 };

    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_swapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_renderTarget;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_inputTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_inputView;
};
