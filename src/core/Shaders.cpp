#include "core/Shaders.h"

#include "core/Log.h"
#include "core/Text.h"

#include <d3d11shader.h>
#include <d3dcompiler.h>

#include <cstring>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

namespace uc {

namespace {

std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

using Sources = std::vector<std::pair<fs::path, fs::file_time_type>>;

// A file and when it was last written, noted BEFORE the file is read. If it is being saved at that very
// moment, the time noted is the older one, so the next check sees a change and compiles again.
void note(Sources& sources, const fs::path& path) {
    std::error_code ec;
    sources.emplace_back(path, fs::last_write_time(path, ec));
}

// Resolves #include "x" against the shader root and remembers every file it opened.
class TrackingInclude : public ID3DInclude {
public:
    TrackingInclude(const fs::path& root, Sources& files) : root_(root), files_(files) {}

    HRESULT __stdcall Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* bytes) override {
        fs::path path = root_ / fs::u8path(name);
        note(files_, path);
        std::string text = readText(path);
        if (text.empty()) return E_FAIL;
        char* buffer = new char[text.size()];
        std::memcpy(buffer, text.data(), text.size());
        *data = buffer;
        *bytes = static_cast<UINT>(text.size());
        return S_OK;
    }
    HRESULT __stdcall Close(LPCVOID data) override {
        delete[] static_cast<const char*>(data);
        return S_OK;
    }

private:
    fs::path root_;
    Sources& files_;
};

// What differs between the two kinds of shader: the compiler's name for it, and how the card takes it.
const char* profile(const PixelShader&) {
    return "ps_5_0";
}
const char* profile(const VertexShader&) {
    return "vs_5_0";
}
HRESULT create(ID3D11Device* device, ID3DBlob* code, ComPtr<ID3D11PixelShader>& made) {
    return device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &made);
}
HRESULT create(ID3D11Device* device, ID3DBlob* code, ComPtr<ID3D11VertexShader>& made) {
    return device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &made);
}

}  // namespace

void ShaderLibrary::init(ID3D11Device* device, const fs::path& root, bool doubles, bool extendedDoubles) {
    doubles_ = doubles;
    extendedDoubles_ = extendedDoubles;
    device_ = device;
    root_ = root;
}

PixelShader* ShaderLibrary::pixel(const fs::path& file, const char* entry, const ShaderDefines& defines) {
    for (auto& s : shaders_)
        if (s->file == file && s->entry == entry && s->defines == defines) return s.get();
    auto shader = std::make_unique<PixelShader>();
    shader->file = file;
    shader->entry = entry;
    shader->defines = defines;
    compile(*shader);
    shaders_.push_back(std::move(shader));
    collectErrors();
    return shaders_.back().get();
}

VertexShader* ShaderLibrary::vertex(const fs::path& file, const char* entry, const ShaderDefines& defines) {
    for (auto& s : vertexShaders_)
        if (s->file == file && s->entry == entry && s->defines == defines) return s.get();
    auto shader = std::make_unique<VertexShader>();
    shader->file = file;
    shader->entry = entry;
    shader->defines = defines;
    compile(*shader);
    vertexShaders_.push_back(std::move(shader));
    collectErrors();
    return vertexShaders_.back().get();
}

template <class Shader>
bool ShaderLibrary::compile(Shader& s) {
    const fs::path full = root_ / s.file;
    std::string label = pathUtf8(s.file) + " " + s.entry;
    for (const auto& d : s.defines) label += " " + d.first + "=" + d.second;

    Sources files;
    note(files, full);
    const std::string source = readText(full);
    if (source.empty()) {
        s.sources = files;
        s.error = label + ": can't read " + pathUtf8(full);
        log::error("shader %s", s.error.c_str());
        return false;
    }

    std::vector<D3D_SHADER_MACRO> macros;
    for (const auto& d : s.defines) macros.push_back({d.first.c_str(), d.second.c_str()});
    macros.push_back({nullptr, nullptr});

    TrackingInclude include(root_, files);
    ComPtr<ID3DBlob> code, errors;
    const std::string sourceName = pathUtf8(full);
    HRESULT hr = D3DCompile(source.data(), source.size(), sourceName.c_str(), macros.data(), &include, s.entry.c_str(), profile(s),
                            D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    s.sources = files;
    std::string messages = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
    while (!messages.empty() && (messages.back() == '\n' || messages.back() == '\0')) messages.pop_back();

    decltype(s.shader) made;
    if (SUCCEEDED(hr)) {
        hr = create(device_, code.Get(), made);
        if (FAILED(hr)) messages = "the graphics refused it: " + hrToString(hr);
    }
    // Graphics without double precision refuse a shader that uses it. So do graphics only made
    // out to lack it (UC_PRETEND), by this: asking for such a shader where it cannot run shows
    // up on any PC, and with a reason in plain words.
    if (SUCCEEDED(hr) && !(doubles_ && extendedDoubles_)) {
        ComPtr<ID3D11ShaderReflection> reflection;
        if (SUCCEEDED(D3DReflect(code->GetBufferPointer(), code->GetBufferSize(), __uuidof(ID3D11ShaderReflection),
                                 reinterpret_cast<void**>(reflection.GetAddressOf())))) {
            const UINT64 needs = reflection->GetRequiresFlags();
            const bool plain = (needs & D3D_SHADER_REQUIRES_DOUBLES) != 0;
            const bool extended = (needs & D3D_SHADER_REQUIRES_11_1_DOUBLE_EXTENSIONS) != 0;
            if ((plain || extended) && !doubles_) {
                hr = E_FAIL;
                messages = "the graphics refused it: it uses double precision, which they have not got";
            } else if (extended && !extendedDoubles_) {
                hr = E_FAIL;
                messages = "the graphics refused it: it divides in double precision, which they cannot do";
            }
        } else {
            log::warn("shader %s: could not be asked what it needs of the graphics", label.c_str());
        }
    }
    if (FAILED(hr)) {
        s.error = label + ":\n" + (messages.empty() ? hrToString(hr) : messages);
        log::error("shader %s", s.error.c_str());
        return false;  // s.shader keeps whatever worked before
    }
    if (!messages.empty()) log::warn("shader %s:\n%s", label.c_str(), messages.c_str());
    s.shader = made;
    s.error.clear();
    return true;
}

void ShaderLibrary::collectErrors() {
    lastError_.clear();
    for (const auto& s : shaders_) {
        if (!s->error.empty()) {
            lastError_ = s->error;
            return;
        }
    }
    for (const auto& s : vertexShaders_) {
        if (!s->error.empty()) {
            lastError_ = s->error;
            return;
        }
    }
}

int ShaderLibrary::reloadChanged() {
    int reloaded = 0;
    const auto reload = [&](auto& all) {
        for (auto& s : all) {
            bool changed = false;
            for (const auto& [path, stamp] : s->sources) {
                std::error_code ec;
                auto now = fs::last_write_time(path, ec);
                if (!ec && now != stamp) {
                    changed = true;
                    break;
                }
            }
            if (changed && compile(*s)) {
                ++reloaded;
                log::info("shader reloaded: %s %s", pathUtf8(s->file).c_str(), s->entry.c_str());
            }
        }
    };
    reload(shaders_);
    reload(vertexShaders_);
    collectErrors();
    if (reloaded) ++generation_;
    return reloaded;
}

}  // namespace uc
