#include "core/Gpu.h"
#include "core/Paths.h"
#include "core/Shaders.h"

#include "doctest.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

const char kGood[] = "#include \"shared.hlsli\"\nfloat4 main(float4 p : SV_Position) : SV_Target { return float4(kLevel, 0, 0, 1); }\n";
const char kBroken[] = "#include \"shared.hlsli\"\nfloat4 main(float4 p : SV_Position) : SV_Target { return nonsense; }\n";
const char kOther[] = "float4 main(float4 p : SV_Position) : SV_Target { return float4(0, 1, 0, 1); }\n";

// Writes a file and makes sure its timestamp differs from before, whatever the disk's clock grain.
void write(const fs::path& path, const std::string& text) {
    std::error_code ec;
    const auto before = fs::exists(path) ? fs::last_write_time(path, ec) : fs::file_time_type{};
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
    }
    if (fs::last_write_time(path, ec) == before) fs::last_write_time(path, before + std::chrono::seconds(2), ec);
}

struct Fixture {
    uc::Gpu gpu;
    uc::ShaderLibrary library;
    fs::path root = uc::programFolder() / "test-output" / "shaders";
    Fixture() {
        REQUIRE(gpu.create(nullptr, false));
        fs::remove_all(root);
        fs::create_directories(root);
        write(root / "shared.hlsli", "static const float kLevel = 0.5;\n");
        write(root / "a.hlsl", kGood);
        write(root / "b.hlsl", kOther);
        library.init(gpu.device(), root, gpu.doubles(), gpu.extendedDoubles());
    }
};

}  // namespace

TEST_CASE("shaders: the same file, entry and defines give the same shader; different defines another") {
    Fixture f;
    uc::PixelShader* a = f.library.pixel("a.hlsl");
    REQUIRE(a->ok());
    CHECK(f.library.pixel("a.hlsl") == a);
    uc::PixelShader* variant = f.library.pixel("a.hlsl", "main", {{"EXTRA", "1"}});
    CHECK(variant != a);
    CHECK(variant->ok());
    CHECK(f.library.lastError().empty());
    CHECK(f.library.reloadChanged() == 0);
    CHECK(f.library.generation() == 0);
}

TEST_CASE("shaders: an error is reported until it is fixed, even when shaders compiled after it are fine") {
    Fixture f;
    write(f.root / "a.hlsl", kBroken);
    uc::PixelShader* a = f.library.pixel("a.hlsl");
    CHECK_FALSE(a->ok());
    CHECK(f.library.lastError().find("a.hlsl") != std::string::npos);

    uc::PixelShader* b = f.library.pixel("b.hlsl");  // a later, good shader must not hide the error
    CHECK(b->ok());
    CHECK(f.library.lastError().find("a.hlsl") != std::string::npos);

    write(f.root / "a.hlsl", kGood);
    CHECK(f.library.reloadChanged() == 1);
    CHECK(a->ok());
    CHECK(f.library.lastError().empty());
    CHECK(f.library.generation() == 1);

    CHECK_FALSE(f.library.pixel("missing.hlsl")->ok());
    CHECK(f.library.lastError().find("can't read") != std::string::npos);
}

TEST_CASE("shaders: an edit that breaks a shader keeps the last good one running") {
    Fixture f;
    uc::PixelShader* a = f.library.pixel("a.hlsl");
    REQUIRE(a->ok());
    ID3D11PixelShader* good = a->shader.Get();

    write(f.root / "a.hlsl", kBroken);
    CHECK(f.library.reloadChanged() == 0);
    CHECK(a->shader.Get() == good);  // still the one that worked
    CHECK(a->ok());
    CHECK_FALSE(f.library.lastError().empty());
    CHECK(f.library.generation() == 0);     // nothing new to draw with
    CHECK(f.library.reloadChanged() == 0);  // and the broken file is not compiled over and over
    CHECK_FALSE(f.library.lastError().empty());

    write(f.root / "a.hlsl", kGood);
    CHECK(f.library.reloadChanged() == 1);
    CHECK(a->shader.Get() != good);
    CHECK(f.library.lastError().empty());
    CHECK(f.library.generation() == 1);
}

TEST_CASE("shaders: editing an included file reloads every shader that includes it, and only those") {
    Fixture f;
    uc::PixelShader* a = f.library.pixel("a.hlsl");
    uc::PixelShader* variant = f.library.pixel("a.hlsl", "main", {{"EXTRA", "1"}});
    uc::PixelShader* b = f.library.pixel("b.hlsl");
    ID3D11PixelShader* aBefore = a->shader.Get();
    ID3D11PixelShader* variantBefore = variant->shader.Get();
    ID3D11PixelShader* bBefore = b->shader.Get();

    write(f.root / "shared.hlsli", "static const float kLevel = 0.25;\n");
    CHECK(f.library.reloadChanged() == 2);
    CHECK(a->shader.Get() != aBefore);
    CHECK(variant->shader.Get() != variantBefore);
    CHECK(b->shader.Get() == bBefore);
    CHECK(f.library.generation() == 1);
}
