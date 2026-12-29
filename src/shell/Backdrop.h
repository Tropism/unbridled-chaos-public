#pragma once
#include "kit/Module.h"

// The blurred copy of the picture that shows through the floating panels, giving them a frosted-glass
// look. The picture is drawn into a texture of its own first (picture()), blurred from there, and then
// copied to the screen.
class Backdrop {
public:
    // Gets the textures ready for a window of this size. False if they could not be made or a shader
    // is broken; the panels are then drawn without the frosted look.
    bool prepare(uc::RenderContext& context, int width, int height);

    // Where the picture is drawn while the panels are showing.
    const uc::Texture& picture() const { return picture_; }
    // The blurred picture, a quarter of the size, to be stretched back over the window. The same texture
    // from frame to frame (until the window changes size), so it can be named before it is filled.
    ID3D11ShaderResourceView* blurred() const { return soft_.resource.Get(); }

    // Fills blurred() from picture().
    void blur(uc::RenderContext& context);
    // Copies picture() to `target`, which must be the same size.
    void show(uc::RenderContext& context, ID3D11RenderTargetView* target);

private:
    void pass(uc::RenderContext& context, const uc::Texture& from, ID3D11RenderTargetView* to, int width, int height,
              uc::PixelShader* shader, float stepX, float stepY);

    uc::Texture picture_;  // the window's size
    uc::Texture soft_;     // a quarter of it: the result
    uc::Texture scratch_;  // a quarter of it: the half-way stage of each blur
    uc::ComPtr<ID3D11Buffer> constants_;
    uc::PixelShader* copy_ = nullptr;
    uc::PixelShader* shrink_ = nullptr;
    uc::PixelShader* blur_ = nullptr;
};
