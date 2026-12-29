// See LineCanvas.h.
#include "kit/LineCanvas.h"

#include "kit/Palette.h"

#include <algorithm>
#include <cmath>

namespace uc {
namespace {

const int kPaletteWidth = 1024;

// Must match the Lines buffer in shaders/lines.hlsl.
struct LineConstants {
    float middle[2];
    float middleRest[2];
    float frameSize[2];
    float perUnit;
    float thickness;
    uint32_t colourBy;
    float colourStart;
    float colourSpan;
    float spare;
};
// Must match the Resolve buffer in shaders/lines_resolve.hlsl.
struct ResolveConstants {
    float background[3];
    float brightness;
};

}  // namespace

Drawn LineCanvas::render(RenderContext& context, const LineJob& job, const View2D& view, const ColourSettings& colour, const Frame& frame) {
    if (!frame.target || frame.width <= 0 || frame.height <= 0) return Drawn::Failed;
    if (library_ != &context.shaders) {  // first use: fetch the shaders
        library_ = &context.shaders;
        vertex_ = context.shaders.vertex("kit/shaders/lines.hlsl", "vertex");
        pixel_ = context.shaders.pixel("kit/shaders/lines.hlsl", "pixel");
        resolve_ = context.shaders.pixel("kit/shaders/lines_resolve.hlsl");
        for (Kept& kept : kept_) kept = Kept{};
        palette_ = Texture{};
        lineConstants_ = context.gpu.createConstants(sizeof(LineConstants));
        resolveConstants_ = context.gpu.createConstants(sizeof(ResolveConstants));
    }
    if (!vertex_->ok() || !pixel_->ok() || !resolve_->ok() || !lineConstants_ || !resolveConstants_) return Drawn::Failed;
    Gpu& gpu = context.gpu;

    const int surface = frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0;
    Kept& kept = kept_[surface];
    const size_t count = job.points ? job.lines : 0;
    if (count > 0 && (kept.from != job.from || kept.serial != job.serial)) {
        if (!kept.lines || kept.lines.count < 2 * count || kept.lines.count > 8 * count + 4096) {
            kept.lines = gpu.createPoints(2 * count);
            if (!kept.lines) return Drawn::Failed;
        }
        if (!gpu.setPoints(kept.lines, 0, job.points, 2 * count)) return Drawn::Failed;
        kept.from = job.from;
        kept.serial = job.serial;
    }
    if (!kept.added || kept.added.width != frame.width || kept.added.height != frame.height) {
        // (Full-size numbers where the card can blend them: a million faint lines added into
        // half-size ones lose a little at every sum, and how much goes by the card.)
        kept.added = gpu.createTexture(
            frame.width, frame.height,
            gpu.addsInto(DXGI_FORMAT_R32G32B32A32_FLOAT) ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (!kept.added) return Drawn::Failed;
    }
    const std::string paletteKeyNow = paletteKey(colour);
    if (!palette_ || paletteName_ != paletteKeyNow) {
        palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(colour).row(kPaletteWidth));
        paletteName_ = paletteKeyNow;
        if (!palette_) return Drawn::Failed;
    }

    // ---- The lines, added up ----
    const Point2D centre = centreOf(view);
    LineConstants lines{};
    lines.middle[0] = static_cast<float>(centre.x);
    lines.middle[1] = static_cast<float>(centre.y);
    lines.middleRest[0] = static_cast<float>(centre.x - static_cast<double>(lines.middle[0]));
    lines.middleRest[1] = static_cast<float>(centre.y - static_cast<double>(lines.middle[1]));
    lines.frameSize[0] = static_cast<float>(frame.width);
    lines.frameSize[1] = static_cast<float>(frame.height);
    lines.perUnit = static_cast<float>(frame.height / std::max(view.height, 1e-12));
    lines.thickness = job.thickness;
    lines.colourBy = static_cast<uint32_t>(job.colourBy);
    lines.colourStart = job.colourStart;
    lines.colourSpan = job.colourSpan;
    gpu.setConstants(lineConstants_.Get(), &lines, sizeof(lines));

    ID3D11DeviceContext* device = gpu.context();
    const float nothing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    device->ClearRenderTargetView(kept.added.target.Get(), nothing);
    const size_t shown = std::min(job.shown, count);
    if (shown > 0) {
        ID3D11Buffer* buffer = lineConstants_.Get();
        device->VSSetConstantBuffers(0, 1, &buffer);
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* places = kept.lines.resource.Get();
        device->VSSetShaderResources(0, 1, &places);
        ID3D11ShaderResourceView* colours = palette_.resource.Get();
        device->PSSetShaderResources(1, 1, &colours);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawLaidOver(kept.added.target.Get(), frame.width, frame.height, vertex_->shader.Get(), pixel_->shader.Get(),
                         static_cast<int>(6 * shown));
        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        device->VSSetShaderResources(0, 1, none);
        device->PSSetShaderResources(0, 2, none);
    }

    // ---- What was added up, as a picture ----
    ResolveConstants resolve{};
    resolve.background[0] = 0.0012f;
    resolve.background[1] = 0.0016f;
    resolve.background[2] = 0.0035f;
    resolve.brightness = job.brightness;
    gpu.setConstants(resolveConstants_.Get(), &resolve, sizeof(resolve));
    ID3D11Buffer* constants = resolveConstants_.Get();
    device->PSSetConstantBuffers(0, 1, &constants);
    ID3D11ShaderResourceView* added = kept.added.resource.Get();
    device->PSSetShaderResources(0, 1, &added);
    gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, resolve_->shader.Get());
    ID3D11ShaderResourceView* none = nullptr;
    device->PSSetShaderResources(0, 1, &none);
    return gpu.lost() ? Drawn::Failed : Drawn::Finished;
}

}  // namespace uc
