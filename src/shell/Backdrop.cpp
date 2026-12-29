#include "Backdrop.h"

#include <algorithm>

namespace {

// Must match the Backdrop buffer in shell/shaders/backdrop.hlsl.
struct Constants {
    float targetSize[2];
    float texel[2];
    float step[2];
    float spare[2];
};

// How much smaller the blurred copy is than the picture. Blurring a small copy is quick, and stretching
// it back up only makes it softer.
const int kShrink = 4;
// The blur is done twice, the second time reaching further: together they blur about 40 pixels of the
// full-size picture, enough that nothing behind a panel can be made out but its colours.
const float kReach[2] = {1.2f, 2.4f};

}  // namespace

bool Backdrop::prepare(uc::RenderContext& context, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (!copy_) {
        copy_ = context.shaders.pixel("shell/shaders/backdrop.hlsl", "copy");
        shrink_ = context.shaders.pixel("shell/shaders/backdrop.hlsl", "shrink");
        blur_ = context.shaders.pixel("shell/shaders/backdrop.hlsl", "blur");
    }
    if (!constants_) constants_ = context.gpu.createConstants(sizeof(Constants));
    if (!picture_ || picture_.width != width || picture_.height != height) {
        const int smallWidth = std::max(1, (width + kShrink - 1) / kShrink), smallHeight = std::max(1, (height + kShrink - 1) / kShrink);
        picture_ = context.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        soft_ = context.gpu.createTexture(smallWidth, smallHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
        scratch_ = context.gpu.createTexture(smallWidth, smallHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
    }
    return picture_ && soft_ && scratch_ && constants_ && copy_->ok() && shrink_->ok() && blur_->ok();
}

void Backdrop::pass(uc::RenderContext& context, const uc::Texture& from, ID3D11RenderTargetView* to, int width, int height,
                    uc::PixelShader* shader, float stepX, float stepY) {
    uc::Gpu& gpu = context.gpu;
    Constants c{};
    c.targetSize[0] = static_cast<float>(width);
    c.targetSize[1] = static_cast<float>(height);
    c.texel[0] = 1.0f / static_cast<float>(from.width);
    c.texel[1] = 1.0f / static_cast<float>(from.height);
    c.step[0] = stepX * c.texel[0];
    c.step[1] = stepY * c.texel[1];
    gpu.setConstants(constants_.Get(), &c, sizeof(c));
    ID3D11Buffer* buffer = constants_.Get();
    gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
    ID3D11ShaderResourceView* source = from.resource.Get();
    gpu.context()->PSSetShaderResources(0, 1, &source);
    ID3D11SamplerState* sampler = gpu.linearWrapSampler();
    gpu.context()->PSSetSamplers(0, 1, &sampler);
    gpu.drawRect(to, {0, 0, width, height}, shader->shader.Get());
    ID3D11ShaderResourceView* none = nullptr;
    gpu.context()->PSSetShaderResources(0, 1, &none);
}

void Backdrop::blur(uc::RenderContext& context) {
    if (!picture_ || !soft_ || !scratch_) return;
    pass(context, picture_, soft_.target.Get(), soft_.width, soft_.height, shrink_, 0.0f, 0.0f);
    for (float reach : kReach) {
        pass(context, soft_, scratch_.target.Get(), soft_.width, soft_.height, blur_, reach, 0.0f);  // across
        pass(context, scratch_, soft_.target.Get(), soft_.width, soft_.height, blur_, 0.0f, reach);  // then down
    }
}

void Backdrop::show(uc::RenderContext& context, ID3D11RenderTargetView* target) {
    if (!picture_) return;
    pass(context, picture_, target, picture_.width, picture_.height, copy_, 0.0f, 0.0f);
}
