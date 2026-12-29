// A small but complete module: a field of numbers worked out by field.hlsl, drawn and coloured by the
// kit's FieldCanvas, with zooming, panning and sharpening all handled for it.
//
// To start a new module: copy this folder, give the copy a plain lower-case name (say "lyapunov"),
// rename register_template below to register_<that name>, change the shader path, id and title, and
// rewrite field.hlsl and the same sum in evaluate() below. The build finds the folder by itself and the
// module appears in the app. Deleting the folder removes it.
//
// The sum is written twice on purpose, once for the graphics card and once for the processor: the tests
// draw the field on the card and check it against evaluate(), which catches a slip in either.
//
// This folder's name starts with "_", so it is compiled and tested but left out of the app.
#include "kit/FieldCanvas.h"
#include "kit/Module.h"

#include <cmath>
#include <cstring>

namespace uc::modules::template_ {
namespace {

// Must match the Template buffer in field.hlsl.
struct Constants {
    float ringSpacing = 0.25f;
    float spare[3] = {};
};

class TemplateModule final : public Module {
public:
    const ModuleInfo& info() const override { return info_; }
    bool canBeLit() const override { return true; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        scene.view = {0.0, 0.0, 4.0};
        scene.params["ringSpacing"] = 0.25;
        return scene;
    }

    // The module's settings, as data: the shell makes the slider.
    const std::vector<ParamSpec>& params() const override { return params_; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        return canvas(frame.surface).render(context, job(context, scene, frame.width, frame.height), frame);
    }

    // The same sum as field.hlsl, on the processor.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        value = std::sqrt(x * x + y * y) / ringSpacing(scene);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        return canvas(0).renderField(context, job(context, scene, width, height), field, coarseness);
    }

private:
    // A setting from a scene file can be anything: keep it to values the sum can use.
    static float ringSpacing(const Scene& scene) {
        const double spacing = scene.param("ringSpacing", 0.25);
        return static_cast<float>(spacing >= 0.001 ? (spacing <= 1000.0 ? spacing : 1000.0) : 0.001);  // also catches not-a-number
    }

    FieldJob job(RenderContext& context, const Scene& scene, int width, int height) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            shader_ = context.shaders.pixel("modules/_template/field.hlsl");
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
        }
        constants_.ringSpacing = ringSpacing(scene);

        FieldJob job;
        job.view = scene.view;
        job.width = width;
        job.height = height;
        job.shader = shader_;  // no double-precision version: this module does not zoom deep
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        // Any number that changes when the settings do: here, the setting's own bits.
        uint32_t bits = 0;
        std::memcpy(&bits, &constants_.ringSpacing, sizeof(bits));
        job.settings = bits;
        job.costPerPixel = 1.0;     // one sum per pixel
        job.colour = scene.colour;  // palette, offset and so on: the shell's colour panel sets these
        return job;
    }

    static ParamSpec ringSpacingSpec() {
        ParamSpec spec;
        spec.id = "ringSpacing";
        spec.label = "Ring spacing";
        spec.help = "How far apart the rings are.";
        spec.lowest = 0.001;
        spec.highest = 1000.0;
        spec.start = 0.25;
        spec.logarithmic = true;
        return spec;
    }

    ModuleInfo info_{"template", "Template", "A starting point for new modules."};
    std::vector<ParamSpec> params_{ringSpacingSpec()};
    // One canvas for each picture the app may be drawing at once (the window's, a small one in its
    // corner, one being saved to a file), so that they do not make each other start again.
    FieldCanvas& canvas(int surface) { return canvas_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }
    FieldCanvas canvas_[Frame::kSurfaces];
    Constants constants_;
    const ShaderLibrary* library_ = nullptr;
    PixelShader* shader_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::template_

namespace uc::modules {

// The module's one entry point: the name must be register_ followed by the folder's name
// (without the leading "_").
void register_template(ModuleRegistry& registry) {
    registry.add(std::make_unique<template_::TemplateModule>());
}

}  // namespace uc::modules
