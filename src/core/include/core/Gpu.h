#pragma once
#include <windows.h>

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

namespace uc {

using Microsoft::WRL::ComPtr;

// A 2D texture, with a view to draw into it and a view to read it in a shader.
struct Texture {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> resource;
    int width = 0;
    int height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;

    explicit operator bool() const { return texture != nullptr; }
};

// A list of points (four numbers each) that a vertex shader can read as a Buffer<float4>. Any run of
// them can be rewritten, as often as every frame.
struct PointBuffer {
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11ShaderResourceView> resource;
    size_t count = 0;  // how many points it has room for

    explicit operator bool() const { return buffer != nullptr; }
};

// A rectangle of pixels in a render target: left and top inside, right and bottom outside.
struct PixelRect {
    int left = 0, top = 0, right = 0, bottom = 0;
    int width() const { return right - left; }
    int height() const { return bottom - top; }
};

// The Direct3D device, and the window's swap chain when there is a window.
class Gpu {
public:
    Gpu() = default;
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;
    ~Gpu();

    // hwnd may be null: a device with no window, for rendering straight to files. If it comes back
    // false, failure() says why in words fit to show the user.
    bool create(HWND hwnd, bool debugLayer);
    const std::string& failure() const { return failure_; }

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11DeviceContext* context() const { return context_.Get(); }
    const std::string& adapterName() const { return adapterName_; }
    // Drawing is done by Windows' software graphics, on the processor: everything works, slowly.
    bool software() const { return software_; }
    // Whether an adapter, by what Windows says of it, is its software graphics. Windows marks the
    // one it always has with a flag (2). Where a PC's own graphics have no working driver (and in
    // a virtual machine with none at all) the first adapter is the same thing without the mark,
    // known by who made it and what it is: Microsoft's (0x1414) "Basic Render Driver" (0x8c).
    static bool softwareAdapter(unsigned vendor, unsigned device, unsigned flags) {
        return (flags & 2u) != 0 || (vendor == 0x1414u && device == 0x8cu);
    }
    // ...and nobody asked for that: no graphics adapter in the PC could run the program.
    bool fellBack() const { return fellBack_; }
    // Whether shaders may use double-precision numbers on this graphics card.
    bool doubles() const { return doubles_; }
    // Whether they may also divide them (and a few other things the basic support leaves out). A shader
    // that does needs this as well; one that only adds and multiplies does not.
    bool extendedDoubles() const { return extendedDoubles_; }
    // The device was lost (driver reset, card removed): nothing more can be drawn with it.
    bool lost() const;

    // ---- The window's picture ----
    bool resize(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    ID3D11RenderTargetView* backBuffer() const { return backBufferView_.Get(); }
    // Blocks until the swap chain is ready for the next frame (keeps input-to-picture delay short).
    void waitForFrame();
    // Shows the back buffer. Returns false if the window is covered and nothing was shown.
    bool present();

    // ---- Drawing ----
    Texture createTexture(int width, int height, DXGI_FORMAT format);
    // A texture filled with these pixels (4 bytes each: red, green, blue, alpha), for reading in shaders.
    Texture createTexture(int width, int height, const std::vector<uint8_t>& rgba);
    // A texture that is a table of numbers for a shader to look things up in (with Load, not a
    // sampler): `data` holds width x height entries of bytesEach bytes, rows top to bottom, in a
    // format such as DXGI_FORMAT_R32G32B32A32_UINT. It cannot be drawn into or changed.
    Texture createTable(int width, int height, DXGI_FORMAT format, const void* data, size_t bytesEach);
    // Smooth sampling that wraps round at the edges (for palettes).
    ID3D11SamplerState* linearWrapSampler() const { return linearWrap_.Get(); }
    // Draws one triangle that covers `rect` of `target` with this pixel shader. The shader's SV_Position
    // is in the target's own pixels, whatever the rectangle. Texture slots and constant buffers are the
    // caller's to set beforehand.
    void drawRect(ID3D11RenderTargetView* target, const PixelRect& rect, ID3D11PixelShader* shader);
    // Room for `count` points. Empty if it could not be made.
    PointBuffer createPoints(size_t count);
    // Rewrites `count` of its points, starting at point `first`, from `xyzw` (4 floats a point).
    bool setPoints(const PointBuffer& points, size_t first, const float* xyzw, size_t count);
    // Draws `vertices` vertices over the whole of `target` (width x height), ADDING what they draw to
    // what is already there: light on light, for things that glow, or counts on counts. As triangles
    // (three vertices each), or as single points, each landing in the one pixel it falls in. The vertex
    // shader makes each position from SV_VertexID (there is no vertex data); what it and the pixel
    // shader read is the caller's to set beforehand.
    enum class Shapes { Triangles, Points };
    void drawAdded(ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader, ID3D11PixelShader* pixelShader,
                   int vertices, Shapes shapes = Shapes::Triangles);
    // The same, but each pixel drawn says how much of what is already there it hides: the pixel
    // shader gives two colours, SV_Target0 (what to add) and SV_Target1 (the share hidden, a colour
    // at a time), and what is kept is target0 + (1 - target1) x what was there. With target1
    // nothing this is drawAdded; with it the pixel's cover, the new lies over the old like ink.
    // Triangles are laid down in the order of their vertices.
    void drawLaidOver(ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader,
                      ID3D11PixelShader* pixelShader, int vertices, Shapes shapes = Shapes::Triangles);
    // Whether drawAdded can draw into a texture of this format on this card.
    bool addsInto(DXGI_FORMAT format) const;
    // A constant buffer of this many bytes (rounded up to 16), to be filled with setConstants.
    ComPtr<ID3D11Buffer> createConstants(size_t bytes);
    void setConstants(ID3D11Buffer* buffer, const void* data, size_t bytes);
    // Waits until the graphics card has finished everything submitted so far.
    void finish();
    // Fills a texture of floats (one, two or four a pixel: R32_FLOAT, R32G32_FLOAT,
    // R32G32B32A32_FLOAT) from numbers worked out on the processor, row after row with no padding.
    bool write(const Texture& texture, const float* values);
    // Copies a texture's pixels out, row after row with no padding. False if it cannot be read.
    bool read(const Texture& texture, std::vector<uint8_t>& bytes);

    // Writes the debug layer's warnings and errors to the log; returns how many there were.
    int drainDebugMessages();

private:
    bool createBackBufferView();
    bool createDrawingStates();

    ComPtr<IDXGIFactory2> factory_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain2> swapChain_;
    ComPtr<ID3D11Texture2D> backBuffer_;
    ComPtr<ID3D11RenderTargetView> backBufferView_;
    ComPtr<ID3D11InfoQueue> infoQueue_;
    ComPtr<ID3D11VertexShader> fullscreenVs_;
    ComPtr<ID3D11RasterizerState> rasterizer_;
    ComPtr<ID3D11BlendState> adding_;
    ComPtr<ID3D11BlendState> layingOver_;
    void drawBlended(ID3D11BlendState* blend, ID3D11RenderTargetView* target, int width, int height, ID3D11VertexShader* vertexShader,
                     ID3D11PixelShader* pixelShader, int vertices, Shapes shapes);
    ComPtr<ID3D11Query> finishQuery_;
    // The better way to wait for the card, where Windows has it (10 and later): a fence tells us the
    // moment the work is done, with no polling.
    ComPtr<ID3D11DeviceContext4> fenceContext_;
    ComPtr<ID3D11Fence> fence_;
    HANDLE fenceEvent_ = nullptr;
    uint64_t fenceValue_ = 0;
    ComPtr<ID3D11SamplerState> linearWrap_;
    HANDLE frameWaitable_ = nullptr;
    UINT swapChainFlags_ = 0;
    std::string adapterName_;
    int width_ = 0;
    int height_ = 0;
    bool doubles_ = false;
    bool extendedDoubles_ = false;
    bool lost_ = false;
    unsigned long long loseAt_ = 0;  // UC_PRETEND's lost-after: the tick count at which to say it is lost
    bool software_ = false;
    bool fellBack_ = false;
    std::string failure_;
    bool reportedPresentError_ = false;
};

}  // namespace uc
