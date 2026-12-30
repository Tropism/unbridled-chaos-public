#include "core/Gpu.h"

#include "core/Log.h"
#include "core/Text.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace uc {

namespace {

// One triangle that covers the whole viewport, made from the vertex number alone (no vertex buffer).
const char kFullscreenVs[] =
    "float4 main(uint id : SV_VertexID) : SV_Position {\n"
    "    return float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0);\n"
    "}\n";

// A loop a pixel shader cannot shorten or work out beforehand, for measuring how fast these
// graphics get through one: z squared plus c for a c that never flies away, `goes` times over.
const char kPacePs[] =
    "cbuffer Pace : register(b0) { uint goes; uint spare0; uint spare1; uint spare2; };\n"
    "float4 main(float4 position : SV_Position) : SV_Target {\n"
    "    REAL cx = -0.1 + position.x * 1.0e-7, cy = 0.1 + position.y * 1.0e-7;\n"
    "    REAL x = 0.0, y = 0.0;\n"
    "    [loop] for (uint i = 0; i < goes; ++i) {\n"
    "        REAL next = x * x - y * y + cx;\n"
    "        y = 2.0 * x * y + cy;\n"
    "        x = next;\n"
    "    }\n"
    "    return float4((float)x, (float)y, 0.0, 1.0);\n"
    "}\n";

double clockSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int bytesPerPixel(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R8_UINT:
        return 1;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_R32_FLOAT:
        return 4;
    case DXGI_FORMAT_R32G32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        return 8;
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return 16;
    default:
        return 0;
    }
}

// A variable of the environment, or nothing; and a name in small letters, to compare by.
std::wstring environment(const wchar_t* name) {
    std::wstring value(256, L'\0');
    DWORD length = GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    if (length >= value.size()) {  // (too long for that: it has said how long, so ask again)
        value.assign(length, L'\0');
        length = GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    }
    value.resize(length < value.size() ? length : 0);
    return value;
}
std::wstring lowered(std::wstring text) {
    for (wchar_t& letter : text) letter = static_cast<wchar_t>(towlower(letter));
    return text;
}

}  // namespace

Gpu::~Gpu() {
    // (For trials on slow graphics: how near anything came to the two seconds at which Windows
    // stops a driver.)
    if (longestWait_ >= 0.25 && slower_ == 1.0)
        log::info("graphics: the longest that one lot of drawing kept the graphics busy was %.2f s", longestWait_);
    if (context_) context_->ClearState();
    if (frameWaitable_) CloseHandle(frameWaitable_);
    if (fenceEvent_) CloseHandle(fenceEvent_);
}

bool Gpu::create(HWND hwnd, bool debugLayer) {
    failure_ = "The graphics could not be started. The log says more.";  // (unless something below knows better)
    HRESULT hr = CreateDXGIFactory2(debugLayer ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&factory_));
    if (FAILED(hr) && debugLayer) hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory_));
    if (FAILED(hr)) {
        log::error("CreateDXGIFactory2 failed: %s", hrToString(hr).c_str());
        return false;
    }

    // UC_PRETEND in the environment (the app's --pretend sets it) makes this PC out to be less
    // than it is, so that what the program does on a lesser one can be tried here: a list, with
    // commas, of "no-doubles", "no-extended-doubles", "no-hardware" (no graphics adapter but
    // Windows' software one), "no-graphics" (none at all), "lost-after=SECONDS" (the graphics
    // driver gives out that long after starting; the app does not pass this one on to the run
    // it starts in its place) and "lost-again-after=SECONDS" (which it does), and "slow-graphics"
    // (graphics a hundred times slower than they are, by every time measured of them).
    const std::wstring pretend = L"," + lowered(environment(L"UC_PRETEND")) + L",";
    auto pretends = [&pretend](const wchar_t* what) { return pretend.find(std::wstring(L",") + what + L",") != std::wstring::npos; };
    const bool noHardware = pretends(L"no-hardware") || pretends(L"no-graphics");

    // The adapters to try, in order. Left to itself the program prefers the discrete graphics card
    // on machines that also have integrated graphics, then any other adapter, and last the one
    // Windows works out on the processor, which is slow but which every PC has. UC_ADAPTER in the
    // environment (the app's --adapter sets it, and the tests go by it too) asks for one: any
    // adapter with those letters in its name ("AMD"), or "software". An adapter asked for and
    // not found is a failure: a run meant to try one card must never quietly try another.
    struct Candidate {
        ComPtr<IDXGIAdapter1> adapter;  // null: Direct3D finds Windows' software adapter itself
        bool software = false;
    };
    std::vector<Candidate> candidates;
    auto softwareOne = [this]() {
        // (Asked of the same factory the window's picture will come from, where it can be.)
        Candidate one;
        one.software = true;
        ComPtr<IDXGIFactory4> factory4;
        if (SUCCEEDED(factory_.As(&factory4))) factory4->EnumWarpAdapter(IID_PPV_ARGS(&one.adapter));
        return one;
    };
    const std::wstring wanted = lowered(environment(L"UC_ADAPTER"));
    if (wanted == L"software") {
        candidates.push_back(softwareOne());
    } else if (!wanted.empty()) {
        std::string here;
        ComPtr<IDXGIAdapter1> each;
        for (UINT i = 0; candidates.empty() && SUCCEEDED(factory_->EnumAdapters1(i, &each)) && each; ++i) {
            DXGI_ADAPTER_DESC1 desc;
            each->GetDesc1(&desc);
            here += (here.empty() ? "" : ", ") + toUtf8(desc.Description);
            if (lowered(desc.Description).find(wanted) != std::wstring::npos)
                candidates.push_back({each, softwareAdapter(desc.VendorId, desc.DeviceId, desc.Flags)});
        }
        if (candidates.empty()) {
            failure_ = "No graphics adapter in this PC has \"" + toUtf8(wanted) + "\" in its name. The ones it has are: " + here +
                       ". (Or ask for \"software\".)";
            log::error("no graphics adapter here has \"%s\" in its name (there are: %s; or \"software\")", toUtf8(wanted).c_str(),
                       here.c_str());
            return false;
        }
    } else {
        if (!noHardware) {
            ComPtr<IDXGIAdapter1> preferred;
            ComPtr<IDXGIFactory6> factory6;
            if (SUCCEEDED(factory_.As(&factory6)))
                factory6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&preferred));
            LUID first{};
            if (preferred) {
                DXGI_ADAPTER_DESC1 desc;
                preferred->GetDesc1(&desc);
                first = desc.AdapterLuid;
                if (!softwareAdapter(desc.VendorId, desc.DeviceId, desc.Flags)) candidates.push_back({preferred, false});
            }
            ComPtr<IDXGIAdapter1> each;
            for (UINT i = 0; SUCCEEDED(factory_->EnumAdapters1(i, &each)) && each; ++i) {
                DXGI_ADAPTER_DESC1 desc;
                each->GetDesc1(&desc);
                const bool same = preferred && desc.AdapterLuid.LowPart == first.LowPart && desc.AdapterLuid.HighPart == first.HighPart;
                if (!same && !softwareAdapter(desc.VendorId, desc.DeviceId, desc.Flags)) candidates.push_back({each, false});
            }
        }
        if (!pretends(L"no-graphics")) candidates.push_back(softwareOne());
    }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL level{};
    bool debugMissing = false;
    hr = E_FAIL;
    for (const Candidate& candidate : candidates) {
        const D3D_DRIVER_TYPE driver = candidate.adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_WARP;
        std::string name;
        if (candidate.adapter) {
            DXGI_ADAPTER_DESC1 desc;
            candidate.adapter->GetDesc1(&desc);
            name = toUtf8(desc.Description);
        }
        if (candidate.software) name = name.empty() ? "Windows' software graphics" : "Windows' software graphics (" + name + ")";
        hr = D3D11CreateDevice(candidate.adapter.Get(), driver, nullptr, debugLayer ? D3D11_CREATE_DEVICE_DEBUG : 0, levels,
                               ARRAYSIZE(levels), D3D11_SDK_VERSION, &device_, &level, &context_);
        if (FAILED(hr) && debugLayer) {
            debugMissing = true;
            hr = D3D11CreateDevice(candidate.adapter.Get(), driver, nullptr, 0, levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, &device_,
                                   &level, &context_);
        }
        if (SUCCEEDED(hr)) {
            adapterName_ = name;
            software_ = candidate.software;
            // (Fallen back: nobody asked for the software one, and nothing else here would do.)
            fellBack_ = candidate.software && wanted.empty();
            break;
        }
        log::warn("graphics: %s cannot run the program (it needs DirectX 11): %s", name.c_str(), hrToString(hr).c_str());
    }
    if (FAILED(hr)) {
        failure_ =
            "This PC's graphics cannot run Unbridled Chaos. It needs graphics that support DirectX 11: a graphics card, "
            "or the graphics built into the processor. Nearly any PC made since about 2012 has them, so the likeliest "
            "cure is a newer graphics driver from the maker of the PC or of its graphics.";
        log::error("no graphics adapter here could be started: %s", hrToString(hr).c_str());
        return false;
    }
    if (debugMissing) log::warn("D3D11 debug layer not available (install Windows 'Graphics Tools'); continuing without it");
    if (fellBack_) log::warn("graphics: nothing here but Windows' software graphics could run the program; pictures will be slow to draw");
    if (debugLayer) device_.As(&infoQueue_);

    D3D11_FEATURE_DATA_DOUBLES doubles{};
    doubles_ =
        SUCCEEDED(device_->CheckFeatureSupport(D3D11_FEATURE_DOUBLES, &doubles, sizeof(doubles))) && doubles.DoublePrecisionFloatShaderOps;
    D3D11_FEATURE_DATA_D3D11_OPTIONS more{};
    extendedDoubles_ = doubles_ && SUCCEEDED(device_->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &more, sizeof(more))) &&
                       more.ExtendedDoublesShaderInstructions;
    if (pretends(L"no-doubles")) doubles_ = extendedDoubles_ = false;
    if (pretends(L"no-extended-doubles")) extendedDoubles_ = false;
    // (Graphics a hundred times slower than they are: every time measured of them is taken to be
    // that much longer, so that what is done for slow graphics can be tried on fast ones.)
    if (pretends(L"slow-graphics")) slower_ = 100.0;
    for (const wchar_t* token : {L",lost-after=", L",lost-again-after="}) {
        const size_t found = pretend.find(token);
        if (found != std::wstring::npos)
            loseAt_ = GetTickCount64() + static_cast<ULONGLONG>(1000.0 * _wtof(pretend.c_str() + found + wcslen(token)));
    }
    if (pretend.size() > 2) log::warn("graphics: pretending (%s)", toUtf8(pretend.substr(1, pretend.size() - 2)).c_str());
    log::info("graphics: %s, feature level %x, double precision %s%s", adapterName_.c_str(), static_cast<unsigned>(level),
              doubles_ ? (extendedDoubles_ ? "yes" : "yes (no division)") : "no", infoQueue_ ? ", debug layer on" : "");

    if (!createDrawingStates()) return false;
    if (!hwnd) return true;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    swapChainFlags_ = desc.Flags;

    ComPtr<IDXGISwapChain1> swapChain1;
    hr = factory_->CreateSwapChainForHwnd(device_.Get(), hwnd, &desc, nullptr, nullptr, &swapChain1);
    if (FAILED(hr) || FAILED(swapChain1.As(&swapChain_))) {
        log::error("CreateSwapChainForHwnd failed: %s", hrToString(hr).c_str());
        return false;
    }
    factory_->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);  // fullscreen is the window's own business
    swapChain_->SetMaximumFrameLatency(1);
    frameWaitable_ = swapChain_->GetFrameLatencyWaitableObject();

    DXGI_SWAP_CHAIN_DESC1 actual;
    swapChain_->GetDesc1(&actual);
    width_ = static_cast<int>(actual.Width);
    height_ = static_cast<int>(actual.Height);
    return createBackBufferView();
}

bool Gpu::createDrawingStates() {
    ComPtr<ID3DBlob> code, errors;
    HRESULT hr =
        D3DCompile(kFullscreenVs, sizeof(kFullscreenVs) - 1, "fullscreen", nullptr, nullptr, "main", "vs_5_0", 0, 0, &code, &errors);
    if (SUCCEEDED(hr)) hr = device_->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &fullscreenVs_);

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (SUCCEEDED(hr)) hr = device_->CreateRasterizerState(&raster, &rasterizer_);

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].SrcBlendAlpha = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].BlendOp = blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) hr = device_->CreateBlendState(&blend, &adding_);
    // What is there is kept by as much as the pixel shader's second colour leaves of it.
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC1_COLOR;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC1_ALPHA;
    if (SUCCEEDED(hr)) hr = device_->CreateBlendState(&blend, &layingOver_);

    D3D11_QUERY_DESC query{};
    query.Query = D3D11_QUERY_EVENT;
    if (SUCCEEDED(hr)) hr = device_->CreateQuery(&query, &finishQuery_);
    if (SUCCEEDED(hr)) {
        // Optional: without these, finish() falls back to the query above.
        ComPtr<ID3D11Device5> device5;
        if (SUCCEEDED(device_.As(&device5)) && SUCCEEDED(context_.As(&fenceContext_)) &&
            SUCCEEDED(device5->CreateFence(0, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) {
            fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!fenceEvent_) fence_.Reset();
        }
        log::info("graphics: waiting for the card by %s", fence_ ? "fence" : "query");
    }

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (SUCCEEDED(hr)) hr = device_->CreateSamplerState(&sampler, &linearWrap_);

    if (FAILED(hr)) {
        log::error("graphics: setting up drawing failed: %s", hrToString(hr).c_str());
        return false;
    }
    return true;
}

bool Gpu::createBackBufferView() {
    HRESULT hr = swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer_));
    if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(backBuffer_.Get(), nullptr, &backBufferView_);
    if (FAILED(hr)) {
        log::error("back buffer view: %s", hrToString(hr).c_str());
        return false;
    }
    return true;
}

bool Gpu::resize(int width, int height) {
    if (!swapChain_ || width <= 0 || height <= 0) return true;
    if (width == width_ && height == height_) return true;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    backBufferView_.Reset();
    backBuffer_.Reset();
    context_->Flush();
    HRESULT hr = swapChain_->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, swapChainFlags_);
    if (FAILED(hr)) {
        log::error("ResizeBuffers(%d, %d) failed: %s", width, height, hrToString(hr).c_str());
        return false;
    }
    width_ = width;
    height_ = height;
    return createBackBufferView();
}

void Gpu::waitForFrame() {
    if (frameWaitable_) WaitForSingleObjectEx(frameWaitable_, 1000, TRUE);
}

bool Gpu::present() {
    if (!swapChain_) return true;
    HRESULT hr = swapChain_->Present(1, 0);
    if (hr == DXGI_STATUS_OCCLUDED) return false;
    if (FAILED(hr) && !reportedPresentError_) {
        reportedPresentError_ = true;
        log::error("Present failed: %s", hrToString(hr).c_str());
        if (hr == DXGI_ERROR_DEVICE_REMOVED) log::error("device removed: %s", hrToString(device_->GetDeviceRemovedReason()).c_str());
    }
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR) lost_ = true;
    return true;
}

Texture Gpu::createTexture(int width, int height, DXGI_FORMAT format) {
    Texture t;
    if (width <= 0 || height <= 0) return t;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = device_->CreateTexture2D(&desc, nullptr, &t.texture);
    if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(t.texture.Get(), nullptr, &t.target);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(t.texture.Get(), nullptr, &t.resource);
    if (FAILED(hr)) {
        log::error("graphics: a %dx%d texture could not be made: %s", width, height, hrToString(hr).c_str());
        return Texture{};
    }
    t.width = width;
    t.height = height;
    t.format = format;
    return t;
}

bool Gpu::write(const Texture& texture, const float* values) {
    const int floats = texture.format == DXGI_FORMAT_R32_FLOAT            ? 1
                       : texture.format == DXGI_FORMAT_R32G32_FLOAT       ? 2
                       : texture.format == DXGI_FORMAT_R32G32B32A32_FLOAT ? 4
                                                                          : 0;
    if (!texture || floats == 0 || !values) return false;
    context_->UpdateSubresource(texture.texture.Get(), 0, nullptr, values, static_cast<UINT>(texture.width * floats) * sizeof(float), 0);
    return true;
}

bool Gpu::lost() const {
    return lost_ || (loseAt_ != 0 && GetTickCount64() >= loseAt_);
}

Texture Gpu::createTexture(int width, int height, const std::vector<uint8_t>& rgba) {
    Texture t;
    if (width <= 0 || height <= 0 || rgba.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 4) return t;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = rgba.data();
    data.SysMemPitch = static_cast<UINT>(width) * 4;
    HRESULT hr = device_->CreateTexture2D(&desc, &data, &t.texture);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(t.texture.Get(), nullptr, &t.resource);
    if (FAILED(hr)) {
        log::error("graphics: a %dx%d texture could not be made: %s", width, height, hrToString(hr).c_str());
        return Texture{};
    }
    t.width = width;
    t.height = height;
    t.format = desc.Format;
    return t;
}

Texture Gpu::createTable(int width, int height, DXGI_FORMAT format, const void* data, size_t bytesEach) {
    Texture t;
    if (width <= 0 || height <= 0 || !data || bytesEach == 0) return t;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = data;
    initial.SysMemPitch = static_cast<UINT>(static_cast<size_t>(width) * bytesEach);
    HRESULT hr = device_->CreateTexture2D(&desc, &initial, &t.texture);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(t.texture.Get(), nullptr, &t.resource);
    if (FAILED(hr)) {
        log::error("graphics: a %dx%d table could not be made: %s", width, height, hrToString(hr).c_str());
        return Texture{};
    }
    t.width = width;
    t.height = height;
    t.format = format;
    return t;
}

void Gpu::drawRect(ID3D11RenderTargetView* target, const PixelRect& rect, ID3D11PixelShader* shader) {
    if (!target || !shader || rect.width() <= 0 || rect.height() <= 0) return;
    D3D11_VIEWPORT viewport{};
    viewport.TopLeftX = static_cast<float>(rect.left);
    viewport.TopLeftY = static_cast<float>(rect.top);
    viewport.Width = static_cast<float>(rect.width());
    viewport.Height = static_cast<float>(rect.height());
    viewport.MaxDepth = 1.0f;
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(rasterizer_.Get());
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(fullscreenVs_.Get(), nullptr, 0);
    context_->PSSetShader(shader, nullptr, 0);
    context_->Draw(3, 0);
    // Unbind, so the target can be read as a texture by the next pass.
    context_->OMSetRenderTargets(0, nullptr, nullptr);
}

int Gpu::bandRows(int height, int left, double heaviestRow) {
    // A band is what the heaviest row seen says takes a quarter of a second, and never more
    // than a sixteenth of the picture (or sixteen rows): the rows are far from as heavy as each
    // other (sky, then the thing looked at), so the rows drawn so far say little about the next.
    const double kLot = 0.25;
    int rows = std::max(16, (height + 15) / 16);
    if (heaviestRow > 0.0) rows = static_cast<int>(std::min<double>(rows, std::max(kLot / heaviestRow, 1.0)));
    return std::max(1, std::min(rows, left));
}

void Gpu::drawRectInBands(ID3D11RenderTargetView* target, const PixelRect& rect, ID3D11PixelShader* shader, double& heaviestRow) {
    if (software_) {
        drawRect(target, rect, shader);
        return;
    }
    finish();  // (so that a band's time is its own)
    double heaviest = heaviestRow, seen = 0.0;
    for (int top = rect.top; top < rect.bottom && !lost();) {
        const int rows = bandRows(rect.height(), rect.bottom - top, heaviest);
        drawRect(target, {rect.left, top, rect.right, top + rows}, shader);
        finish();
        seen = std::max(seen, lastWait_ / rows);
        heaviest = std::max(heaviest, seen);
        top += rows;
    }
    heaviestRow = seen;
}

PointBuffer Gpu::createPoints(size_t count) {
    PointBuffer points;
    if (count == 0 || count > 0x7FFFFFFu) return points;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(count * 16);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = device_->CreateBuffer(&desc, nullptr, &points.buffer);
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    view.Buffer.NumElements = static_cast<UINT>(count);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(points.buffer.Get(), &view, &points.resource);
    if (FAILED(hr)) {
        log::error("graphics: room for %zu points could not be made: %s", count, hrToString(hr).c_str());
        return PointBuffer{};
    }
    points.count = count;
    return points;
}

bool Gpu::setPoints(const PointBuffer& points, size_t first, const float* xyzw, size_t count) {
    if (!points || !xyzw || first > points.count || count > points.count - first) return false;
    if (count == 0) return true;
    D3D11_BOX box{};  // for a buffer, left and right are in bytes
    box.left = static_cast<UINT>(first * 16);
    box.right = static_cast<UINT>((first + count) * 16);
    box.bottom = 1;
    box.back = 1;
    context_->UpdateSubresource(points.buffer.Get(), 0, &box, xyzw, 0, 0);
    return true;
}

void Gpu::drawAdded(ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader, ID3D11PixelShader* pixelShader,
                    int vertices, Shapes shapes) {
    drawBlended(adding_.Get(), target, width, height, vertexShader, pixelShader, vertices, shapes);
}

void Gpu::drawLaidOver(ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader,
                       ID3D11PixelShader* pixelShader, int vertices, Shapes shapes) {
    drawBlended(layingOver_.Get(), target, width, height, vertexShader, pixelShader, vertices, shapes);
}

void Gpu::drawBlended(ID3D11BlendState* blend, ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader,
                      ID3D11PixelShader* pixelShader, int vertices, Shapes shapes) {
    if (!blend || !target || !vertexShader || !pixelShader || width <= 0 || height <= 0 || vertices <= 0) return;
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(width);
    viewport.Height = static_cast<float>(height);
    viewport.MaxDepth = 1.0f;
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->OMSetBlendState(blend, nullptr, 0xFFFFFFFF);
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(rasterizer_.Get());
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(shapes == Shapes::Points ? D3D11_PRIMITIVE_TOPOLOGY_POINTLIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertexShader, nullptr, 0);
    context_->PSSetShader(pixelShader, nullptr, 0);
    context_->Draw(static_cast<UINT>(vertices), 0);
    // Back to how drawRect expects things: plain overwriting, and the target free to be read.
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    context_->OMSetRenderTargets(0, nullptr, nullptr);
}

bool Gpu::addsInto(DXGI_FORMAT format) const {
    UINT support = 0;
    const UINT needed = D3D11_FORMAT_SUPPORT_RENDER_TARGET | D3D11_FORMAT_SUPPORT_BLENDABLE;
    return device_ && SUCCEEDED(device_->CheckFormatSupport(format, &support)) && (support & needed) == needed;
}

ComPtr<ID3D11Buffer> Gpu::createConstants(size_t bytes) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>((bytes + 15) & ~static_cast<size_t>(15));
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> buffer;
    HRESULT hr = device_->CreateBuffer(&desc, nullptr, &buffer);
    if (FAILED(hr)) log::error("graphics: a constant buffer could not be made: %s", hrToString(hr).c_str());
    return buffer;
}

void Gpu::setConstants(ID3D11Buffer* buffer, const void* data, size_t bytes) {
    if (!buffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context_->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, data, bytes);
    context_->Unmap(buffer, 0);
}

void Gpu::finish() {
    const double began = clockSeconds();
    // How long the wait was is kept: it is how long the graphics were busy with what they had been
    // sent, which Windows will not have be two seconds. A wait of half that is said in the log, the
    // first and each time a longer one comes, so that a picture too heavy for some graphics shows
    // up in a trial before it stops somebody's driver. (Not Windows' software graphics, which
    // nothing stops.)
    auto waited = [this, began]() {
        lastWait_ = (clockSeconds() - began) * slower_;
        if (!software_ && slower_ == 1.0 && lastWait_ > 1.0 && lastWait_ > 1.25 * longestWait_)
            log::info("graphics: slow: one lot of drawing kept the graphics busy for %.1f s (Windows stops a driver at 2)", lastWait_);
        longestWait_ = std::max(longestWait_, lastWait_);
    };
    if (fence_) {
        ++fenceValue_;
        if (SUCCEEDED(fenceContext_->Signal(fence_.Get(), fenceValue_)) &&
            SUCCEEDED(fence_->SetEventOnCompletion(fenceValue_, fenceEvent_))) {
            context_->Flush();
            // A healthy card answers in milliseconds. Windows itself gives up on a card after 2 seconds;
            // waiting well past that means it is gone or reset. (Windows' software adapter has no
            // such watchdog and is simply slow: it is given two minutes.)
            if (WaitForSingleObject(fenceEvent_, software_ ? 120000 : 10000) != WAIT_OBJECT_0 || FAILED(device_->GetDeviceRemovedReason()))
                lost_ = true;
            waited();
            return;
        }
        fence_.Reset();  // not usable after all: fall back to asking over and over
    }
    context_->End(finishQuery_.Get());
    BOOL done = FALSE;
    for (;;) {
        HRESULT hr = context_->GetData(finishQuery_.Get(), &done, sizeof(done), 0);
        if (hr == S_OK && done) break;
        if (FAILED(hr)) {  // the device is gone: there is nothing to wait for
            lost_ = true;
            break;
        }
        YieldProcessor();
    }
    waited();
}

double Gpu::secondsAGo() {
    measurePace();
    return secondsAGo_;
}

double Gpu::goesASecond() {
    measurePace();
    return goesASecond_;
}

void Gpu::measurePace() {
    if (paceMeasured_) return;
    paceMeasured_ = true;  // (asked once only, however it goes)
    if (!device_ || lost()) return;
    // (An adapter is as fast the next time it is opened in this run of the program as it was the
    // first: measured once. The tests open the graphics hundreds of times.)
    static std::mutex guard;
    static std::map<std::string, std::pair<double, double>> known;
    // (Graphics made out to be slower are measured as they are, and the answers made out slower.)
    const std::string key = adapterName_ + (doubles_ ? "|d" : "|f");
    {
        std::lock_guard<std::mutex> lock(guard);
        const auto found = known.find(key);
        if (found != known.end()) {
            secondsAGo_ = found->second.first * slower_;
            goesASecond_ = found->second.second / slower_;
            return;
        }
    }
    const D3D_SHADER_MACRO defines[] = {{"REAL", doubles_ ? "double" : "float"}, {nullptr, nullptr}};
    ComPtr<ID3DBlob> code, errors;
    ComPtr<ID3D11PixelShader> shader;
    HRESULT hr = D3DCompile(kPacePs, sizeof(kPacePs) - 1, "pace", defines, nullptr, "main", "ps_5_0", 0, 0, &code, &errors);
    if (SUCCEEDED(hr)) hr = device_->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader);
    const int kWide = 256;
    Texture target = createTexture(kWide, kWide, DXGI_FORMAT_R32G32B32A32_FLOAT);
    ComPtr<ID3D11Buffer> constants = createConstants(16);
    if (FAILED(hr) || !target || !constants) {
        log::warn("graphics: how fast these graphics are could not be measured: %s", hrToString(hr).c_str());
        return;
    }
    auto timed = [&](int side, uint32_t goes) {
        const uint32_t numbers[4] = {goes, 0, 0, 0};
        setConstants(constants.Get(), numbers, sizeof(numbers));
        ID3D11Buffer* buffer = constants.Get();
        context_->PSSetConstantBuffers(0, 1, &buffer);
        finish();  // (nothing of anybody else's is timed with it)
        const double began = clockSeconds();
        drawRect(target.target.Get(), {0, 0, side, side}, shader.Get());
        finish();
        return std::max(clockSeconds() - began, 1e-7);
    };
    auto quickest = [&](int side, uint32_t goes, int tries) {
        double best = timed(side, goes);
        for (int i = 1; i < tries && !lost(); ++i) best = std::min(best, timed(side, goes));
        return best;
    };
    // One copy of the program measures at a time (two measuring at once time each other's
    // draws): a few seconds' wait at most, and then it measures regardless.
    struct Turn {
        HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\UnbridledChaos.measuring");
        bool mine = false;
        Turn() {
            if (!mutex) return;
            const DWORD waited = WaitForSingleObject(mutex, 5000);
            mine = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
        }
        ~Turn() {
            if (mutex && mine) ReleaseMutex(mutex);
            if (mutex) CloseHandle(mutex);
        }
    } turn;
    // For each size: a first draw to have the driver ready, then four times the goes at a time,
    // each time the quickest of three tries, until a draw takes a fiftieth of a second and
    // the last two fourfolds of goes each took about four times as long. That second rule is
    // there for other programs using the graphics: a draw then waits its turn, by anything
    // up to tenths of a second, and a wait taken for work once stopped this at 64 goes and
    // made the graphics out six thousand times slower than they are. Waiting does not grow
    // with the goes; work does. If it never comes out so (a draw is not let pass a sixth of a
    // second, to stay far from the two at which Windows steps in), the last time is used: too
    // slow if anything, which is the safe side. A time is never made shorter than it was
    // measured, so the answer is never faster than the graphics are. Seconds a go.
    auto measured = [&](int side) {
        timed(side, 4);
        const auto fourfold = [](double more, double fewer) { return more >= 3.0 * fewer && more <= 5.5 * fewer; };
        uint32_t goes = 64;
        double third = quickest(side, goes / 16, 3), second = quickest(side, goes / 4, 3), took = quickest(side, goes, 3);
        while ((took < 0.02 || !fourfold(took, second) || !fourfold(second, third)) && took < 0.16 && goes < 16000000u && !lost()) {
            goes *= 4;
            third = second;
            second = took;
            took = quickest(side, goes, 3);
        }
        took = std::min(took, quickest(side, goes, 2));
        return took / goes;
    };
    const double alone = measured(4);
    const double many = measured(kWide);
    context_->OMSetRenderTargets(0, nullptr, nullptr);  // (the texture drawn into is about to go)
    if (lost()) return;
    const double goesASecond = static_cast<double>(kWide) * kWide / many;
    secondsAGo_ = alone * slower_;
    goesASecond_ = goesASecond / slower_;
    {
        std::lock_guard<std::mutex> lock(guard);
        known[key] = {alone, goesASecond};
    }
    log::info(
        "graphics: speed: a go of a shader's loop takes %.0f thousand-millionths of a second in one pixel; %.2g goes a second in many",
        secondsAGo_ * 1e9, goesASecond_);
}

bool Gpu::read(const Texture& texture, std::vector<uint8_t>& bytes) {
    const int pixelBytes = bytesPerPixel(texture.format);
    if (!texture || pixelBytes == 0) {
        log::error("graphics: this kind of texture cannot be read back (format %d)", static_cast<int>(texture.format));
        return false;
    }
    D3D11_TEXTURE2D_DESC desc;
    texture.texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    HRESULT hr = device_->CreateTexture2D(&desc, nullptr, &staging);
    if (FAILED(hr)) {
        log::error("graphics: staging texture: %s", hrToString(hr).c_str());
        return false;
    }
    context_->CopyResource(staging.Get(), texture.texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    hr = context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) {
        log::error("graphics: reading a texture back: %s", hrToString(hr).c_str());
        return false;
    }
    const size_t rowBytes = static_cast<size_t>(texture.width) * static_cast<size_t>(pixelBytes);
    bytes.resize(rowBytes * static_cast<size_t>(texture.height));
    for (int y = 0; y < texture.height; ++y) {
        const uint8_t* src = static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        std::memcpy(bytes.data() + static_cast<size_t>(y) * rowBytes, src, rowBytes);
    }
    context_->Unmap(staging.Get(), 0);
    return true;
}

int Gpu::drainDebugMessages() {
    if (!infoQueue_) return 0;
    int problems = 0;
    UINT64 count = infoQueue_->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        infoQueue_->GetMessage(i, nullptr, &size);
        std::vector<char> buffer(size);
        auto* message = reinterpret_cast<D3D11_MESSAGE*>(buffer.data());
        if (FAILED(infoQueue_->GetMessage(i, message, &size))) continue;
        std::string text(message->pDescription, message->DescriptionByteLength ? message->DescriptionByteLength - 1 : 0);
        switch (message->Severity) {
        case D3D11_MESSAGE_SEVERITY_CORRUPTION:
        case D3D11_MESSAGE_SEVERITY_ERROR:
            log::error("D3D11: %s", text.c_str());
            ++problems;
            break;
        case D3D11_MESSAGE_SEVERITY_WARNING:
            log::warn("D3D11: %s", text.c_str());
            ++problems;
            break;
        default:
            break;  // info and plain messages are noise
        }
    }
    infoQueue_->ClearStoredMessages();
    return problems;
}

}  // namespace uc
