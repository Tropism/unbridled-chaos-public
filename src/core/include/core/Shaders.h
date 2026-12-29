#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace uc {

// "NAME" defined as "value" before a shader is compiled, to build variants of one file.
using ShaderDefines = std::vector<std::pair<std::string, std::string>>;

// One compiled pixel shader. It stays valid for the library's lifetime; after a live reload the same
// object holds the new code, so callers keep the pointer and read `shader` each time they draw.
struct PixelShader {
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
    bool ok() const { return shader != nullptr; }
    // Why the latest compile failed; empty if it worked. After a failed reload `shader` is still the last
    // version that compiled, so ok() can be true while this is not empty.
    std::string error;

    // What it was compiled from (the library's own bookkeeping).
    std::filesystem::path file;
    std::string entry;
    ShaderDefines defines;
    std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> sources;
};

// One compiled vertex shader, kept and reloaded in the same way.
struct VertexShader {
    Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;
    bool ok() const { return shader != nullptr; }
    std::string error;

    std::filesystem::path file;
    std::string entry;
    ShaderDefines defines;
    std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> sources;
};

// Compiles shaders from .hlsl files and recompiles them when a file changes.
// Files are named relative to the shader root (core/Paths.h): "modules/mandelbrot/field.hlsl".
// #include inside a shader is resolved against the same root.
class ShaderLibrary {
public:
    // `doubles` and `extendedDoubles` are what the graphics say they can do (Gpu::doubles and
    // Gpu::extendedDoubles). A shader that needs what they cannot do is refused here, with a
    // plain reason, whether or not the device itself would have refused it: real graphics
    // without double precision do, and graphics only made out to lack it (UC_PRETEND) do not,
    // so this is what keeps the pretending honest.
    void init(ID3D11Device* device, const std::filesystem::path& root, bool doubles, bool extendedDoubles);

    // The shader for this file, entry point and set of defines; compiled on first use. Never null, but
    // check ok(): a shader that failed to compile is kept (and retried when its files change).
    PixelShader* pixel(const std::filesystem::path& file, const char* entry = "main", const ShaderDefines& defines = {});
    // The same for a vertex shader. Most pictures need none (Gpu::drawRect has its own); this is for
    // those that draw shapes, like lines through space.
    VertexShader* vertex(const std::filesystem::path& file, const char* entry = "main", const ShaderDefines& defines = {});

    // Recompiles every shader whose files changed on disk. Returns how many were reloaded. A shader that
    // no longer compiles keeps running its last good version.
    int reloadChanged();

    // Goes up by one each time reloadChanged reloads anything. Whoever keeps results made with a shader
    // compares this with the number they saw last, to know when those results are stale.
    int generation() const { return generation_; }

    // The error of a shader that does not compile as its files stand now (the first such, if there are
    // several); empty when every shader compiles.
    const std::string& lastError() const { return lastError_; }

private:
    template <class Shader>
    bool compile(Shader& shader);
    void collectErrors();

    ID3D11Device* device_ = nullptr;
    bool doubles_ = true, extendedDoubles_ = true;
    std::filesystem::path root_;
    std::vector<std::unique_ptr<PixelShader>> shaders_;
    std::vector<std::unique_ptr<VertexShader>> vertexShaders_;
    std::string lastError_;
    int generation_ = 0;
};

}  // namespace uc
