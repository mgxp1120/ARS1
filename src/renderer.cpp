#include "renderer.h"

#include "shader_resource.h"

#include <d3dcompiler.h>
#include <dxgi1_2.h>

#include <string>
#include <stdexcept>
#include <winrt/base.h>

using Microsoft::WRL::ComPtr;

namespace
{
    HRESULT CompileShader(
        const char* entryPoint,
        const char* target,
        ComPtr<ID3DBlob>& bytecode,
        std::string* errorText = nullptr) noexcept
    {
        ComPtr<ID3DBlob> errors;
        const HRESULT hr = D3DCompile(
            kArs1PresentShader,
            sizeof(kArs1PresentShader) - 1,
            "ARS1 embedded present.hlsl",
            nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entryPoint,
            target,
            D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0,
            &bytecode,
            &errors);

        if (FAILED(hr) && errorText)
        {
            if (errors && errors->GetBufferPointer())
                errorText->assign(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize());
            else
                *errorText = "D3DCompile falhou sem fornecer uma mensagem.";
        }
        return hr;
    }
}

D3DRenderer::~D3DRenderer()
{
    Shutdown();
}

int D3DRenderer::SelfTest() noexcept
{
    ComPtr<ID3DBlob> vertexShader;
    ComPtr<ID3DBlob> pixelShader;
    std::string errors;

    HRESULT hr = CompileShader("VSMain", "vs_5_0", vertexShader, &errors);
    if (FAILED(hr))
    {
        OutputDebugStringA("ARS1 selftest: VSMain compilation failed.\n");
        OutputDebugStringA(errors.c_str());
        return 10;
    }

    errors.clear();
    hr = CompileShader("PSMain", "ps_5_0", pixelShader, &errors);
    if (FAILED(hr))
    {
        OutputDebugStringA("ARS1 selftest: PSMain compilation failed.\n");
        OutputDebugStringA(errors.c_str());
        return 11;
    }

    OutputDebugStringW(L"ARS1 selftest: shaders VSMain/PSMain compilados com sucesso.\n");
    return 0;
}

void D3DRenderer::Initialize(HWND outputWindow, UINT width, UINT height)
{
    if (!outputWindow || width == 0 || height == 0)
        throw std::runtime_error("Janela ou dimensões de saída inválidas.");

    Shutdown();
    m_outputWindow = outputWindow;
    m_outputWidth = width;
    m_outputHeight = height;

    constexpr D3D_FEATURE_LEVEL requestedLevel = D3D_FEATURE_LEVEL_11_0;
    D3D_FEATURE_LEVEL createdLevel{};
    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        &requestedLevel,
        1,
        D3D11_SDK_VERSION,
        &m_device,
        &createdLevel,
        &m_context);
    if (FAILED(hr))
        throw std::runtime_error("Não foi possível criar o dispositivo Direct3D 11 de hardware.");

    ComPtr<ID3DBlob> vertexBytecode;
    ComPtr<ID3DBlob> pixelBytecode;
    std::string compileErrors;
    hr = CompileShader("VSMain", "vs_5_0", vertexBytecode, &compileErrors);
    if (FAILED(hr))
        throw std::runtime_error("Falha ao compilar VSMain: " + compileErrors);

    compileErrors.clear();
    hr = CompileShader("PSMain", "ps_5_0", pixelBytecode, &compileErrors);
    if (FAILED(hr))
        throw std::runtime_error("Falha ao compilar PSMain: " + compileErrors);

    winrt::check_hresult(m_device->CreateVertexShader(
        vertexBytecode->GetBufferPointer(), vertexBytecode->GetBufferSize(), nullptr, &m_vertexShader));
    winrt::check_hresult(m_device->CreatePixelShader(
        pixelBytecode->GetBufferPointer(), pixelBytecode->GetBufferSize(), nullptr, &m_pixelShader));

    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    winrt::check_hresult(m_device->CreateSamplerState(&samplerDesc, &m_sampler));

    D3D11_RASTERIZER_DESC rasterizerDesc{};
    rasterizerDesc.FillMode = D3D11_FILL_SOLID;
    rasterizerDesc.CullMode = D3D11_CULL_NONE;
    rasterizerDesc.DepthClipEnable = TRUE;
    winrt::check_hresult(m_device->CreateRasterizerState(&rasterizerDesc, &m_rasterizer));

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    winrt::check_hresult(m_device.As(&dxgiDevice));
    winrt::check_hresult(dxgiDevice->GetAdapter(&adapter));
    winrt::check_hresult(adapter->GetParent(IID_PPV_ARGS(&factory)));

    DXGI_SWAP_CHAIN_DESC1 swapDesc{};
    swapDesc.Width = width;
    swapDesc.Height = height;
    swapDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    swapDesc.SampleDesc.Count = 1;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.BufferCount = 2;
    swapDesc.Scaling = DXGI_SCALING_STRETCH;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    winrt::check_hresult(factory->CreateSwapChainForHwnd(
        m_device.Get(), outputWindow, &swapDesc, nullptr, nullptr, &m_swapChain));
    factory->MakeWindowAssociation(outputWindow, DXGI_MWA_NO_ALT_ENTER);

    ComPtr<ID3D11Texture2D> backBuffer;
    winrt::check_hresult(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)));
    winrt::check_hresult(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_renderTarget));

    ComPtr<IDXGIDevice1> dxgiDevice1;
    if (SUCCEEDED(m_device.As(&dxgiDevice1)))
        dxgiDevice1->SetMaximumFrameLatency(1);
}

void D3DRenderer::Shutdown() noexcept
{
    if (m_context)
    {
        ID3D11ShaderResourceView* nullView = nullptr;
        m_context->PSSetShaderResources(0, 1, &nullView);
        m_context->Flush();
    }

    m_inputView.Reset();
    m_inputTexture.Reset();
    m_renderTarget.Reset();
    m_swapChain.Reset();
    m_rasterizer.Reset();
    m_sampler.Reset();
    m_pixelShader.Reset();
    m_vertexShader.Reset();
    m_context.Reset();
    m_device.Reset();
    m_outputWindow = nullptr;
    m_outputWidth = 0;
    m_outputHeight = 0;
}

void D3DRenderer::EnsureInputTexture(UINT width, UINT height, DXGI_FORMAT format)
{
    if (m_inputTexture)
    {
        D3D11_TEXTURE2D_DESC existing{};
        m_inputTexture->GetDesc(&existing);
        if (existing.Width == width && existing.Height == height && existing.Format == format)
            return;
    }

    m_inputView.Reset();
    m_inputTexture.Reset();

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    winrt::check_hresult(m_device->CreateTexture2D(&desc, nullptr, &m_inputTexture));
    winrt::check_hresult(m_device->CreateShaderResourceView(m_inputTexture.Get(), nullptr, &m_inputView));
}

void D3DRenderer::Render(ID3D11Texture2D* capturedFrame)
{
    if (!capturedFrame || !m_context || !m_swapChain || !m_renderTarget)
        return;

    D3D11_TEXTURE2D_DESC sourceDesc{};
    capturedFrame->GetDesc(&sourceDesc);
    if (sourceDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM &&
        sourceDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        return;

    EnsureInputTexture(sourceDesc.Width, sourceDesc.Height, sourceDesc.Format);
    m_context->CopyResource(m_inputTexture.Get(), capturedFrame);

    const FLOAT clearColor[4] = { 0.015f, 0.018f, 0.025f, 1.0f };
    m_context->OMSetRenderTargets(1, m_renderTarget.GetAddressOf(), nullptr);
    m_context->ClearRenderTargetView(m_renderTarget.Get(), clearColor);

    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(m_outputWidth);
    viewport.Height = static_cast<float>(m_outputHeight);
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &viewport);
    m_context->RSSetState(m_rasterizer.Get());

    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    m_context->PSSetShaderResources(0, 1, m_inputView.GetAddressOf());
    m_context->Draw(3, 0);

    ID3D11ShaderResourceView* nullView = nullptr;
    m_context->PSSetShaderResources(0, 1, &nullView);
    m_swapChain->Present(1, 0);
}
