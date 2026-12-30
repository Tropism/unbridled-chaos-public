#include "Environment.h"
#include "core/Gpu.h"

#include "doctest.h"

#include <windows.h>

#include <cwctype>
#include <string>

namespace {

// UC_ADAPTER, set for as long as this lives.
struct AdapterAsked : Environment {
    explicit AdapterAsked(const wchar_t* name) : Environment(L"UC_ADAPTER", name) {}
};

}  // namespace

TEST_CASE("adapter: the one Windows works out on the processor can be asked for, and can do what the program needs") {
    AdapterAsked asked(L"software");
    Environment plain(L"UC_PRETEND", nullptr);  // (this is about what that adapter really can do)
    uc::Gpu gpu;
    REQUIRE(gpu.create(nullptr, false));
    CHECK(gpu.adapterName().find("software") != std::string::npos);
    CHECK(gpu.doubles());
}

TEST_CASE("adapter: one asked for by its name in small letters is the one used") {
    Environment plain(L"UC_PRETEND", nullptr);  // (a PC made out to have no adapters has none to ask for by name)
    // Whichever adapter the program takes when left to itself has a name: ask for it by that.
    AdapterAsked none(nullptr);
    std::string name;
    bool software = false;
    {
        uc::Gpu gpu;
        REQUIRE(gpu.create(nullptr, false));
        name = gpu.adapterName();
        software = gpu.software();
    }
    REQUIRE_FALSE(name.empty());
    // (On a PC with no graphics of its own that is Windows' software adapter, which is asked
    // for by the word and not by what it calls itself.)
    const std::string ask = software ? "SOFTWARE" : name;
    std::wstring small_letters;  // (plain letters only in such names; `small` is a Windows macro)
    bool changed = false;
    for (const char letter : ask) {
        const wchar_t lower = static_cast<wchar_t>(towlower(static_cast<wint_t>(static_cast<unsigned char>(letter))));
        changed = changed || lower != static_cast<wchar_t>(static_cast<unsigned char>(letter));
        small_letters += lower;
    }
    CHECK(changed);  // (or this would not show that the letters' case is left out of it)
    AdapterAsked asked(small_letters.c_str());
    uc::Gpu gpu;
    REQUIRE(gpu.create(nullptr, false));
    CHECK(gpu.adapterName() == name);
}

TEST_CASE("adapter: one that is not there is a failure, never a quiet change to another") {
    AdapterAsked asked(L"no such card anywhere");
    uc::Gpu gpu;
    CHECK_FALSE(gpu.create(nullptr, false));
}

TEST_CASE("adapter: a name far too long to be one is still a name asked for, and not found") {
    const std::wstring endless(600, L'x');
    AdapterAsked asked(endless.c_str());
    uc::Gpu gpu;
    CHECK_FALSE(gpu.create(nullptr, false));
}

TEST_CASE("adapter: Windows' software graphics are known for what they are, marked or not") {
    // Marked as software, whoever's they are.
    CHECK(uc::Gpu::softwareAdapter(0x1414, 0x8c, 2));
    CHECK(uc::Gpu::softwareAdapter(0x1234, 0x5678, 2));
    // Unmarked: what a PC with no working graphics driver, or a virtual machine, has for its first
    // adapter. Taken for a card, the program would give up on it after ten seconds of a slow picture
    // and never tell the user why everything is slow.
    CHECK(uc::Gpu::softwareAdapter(0x1414, 0x8c, 0));
    // A real card of any make is not: NVIDIA's, AMD's, Intel's, and Microsoft's own other devices.
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x10de, 0x2705, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x1002, 0x164e, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x8086, 0x8c, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x1414, 0x8d, 0));
}

TEST_CASE("adapter: a heavy picture's bands go by the heaviest row seen, and are never much of the picture") {
    // Nothing known: a sixteenth of the picture at a time, sixteen rows at the least.
    CHECK(uc::Gpu::bandRows(1080, 1080, 0.0) == 68);
    CHECK(uc::Gpu::bandRows(2160, 2160, 0.0) == 135);
    CHECK(uc::Gpu::bandRows(108, 108, 0.0) == 16);
    CHECK(uc::Gpu::bandRows(10, 10, 0.0) == 10);
    // Light rows change nothing; heavy ones make a band what takes a quarter of a second.
    CHECK(uc::Gpu::bandRows(2160, 2160, 1e-6) == 135);
    CHECK(uc::Gpu::bandRows(2160, 2160, 0.01) == 25);
    CHECK(uc::Gpu::bandRows(2160, 2160, 0.1) == 2);
    CHECK(uc::Gpu::bandRows(2160, 2160, 5.0) == 1);  // (a row is the least there is)
    // The last band is what is left.
    CHECK(uc::Gpu::bandRows(2160, 7, 0.0) == 7);
    CHECK(uc::Gpu::bandRows(2160, 7, 0.01) == 7);
    CHECK(uc::Gpu::bandRows(2160, 1, 5.0) == 1);
}

TEST_CASE("adapter: how fast its shaders' loops go is measured, one pixel alone and many at once") {
    Environment plain(L"UC_PRETEND", nullptr);
    uc::Gpu gpu;
    REQUIRE(gpu.create(nullptr, false));
    const double go = gpu.secondsAGo(), many = gpu.goesASecond();
    MESSAGE(gpu.adapterName() << ": a go takes " << go * 1e9 << " thousand-millionths of a second in one pixel; " << many
                              << " goes a second in many");
    CHECK(go > 0.0);
    CHECK(go < 1e-3);
    CHECK(many > 1.0 / go);         // (many pixels at once get through more than one alone)
    CHECK(gpu.secondsAGo() == go);  // (measured once)
    CHECK(gpu.goesASecond() == many);
    // Made out to be a hundred times slower, the same graphics measure a hundred times slower.
    Environment pretend(L"UC_PRETEND", L"slow-graphics");
    uc::Gpu slow;
    REQUIRE(slow.create(nullptr, false));
    MESSAGE("made out to be slow: " << slow.secondsAGo() * 1e9 << " and " << slow.goesASecond());
    CHECK(slow.secondsAGo() == doctest::Approx(100.0 * go));
    CHECK(slow.goesASecond() == doctest::Approx(many / 100.0));
}
